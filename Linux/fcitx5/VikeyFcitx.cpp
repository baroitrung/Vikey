// fcitx5-vikey: Vikey's Linux core (Linux/ibus/Core.cpp) driven by Fcitx5 instead of IBus.
// Output works like the IBus engine: delete + commit in apps that report surrounding text, otherwise the
// last words stay as pre-edit until they are final (terminals, apps without surrounding text).
#include <fcitx/addonfactory.h>
#include <fcitx/addonmanager.h>
#include <fcitx/addoninstance.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputpanel.h>
#include <fcitx/instance.h>
#include <fcitx/text.h>
#include <fcitx/userinterface.h>
#include <fcitx-utils/key.h>
#include <fcitx-utils/keysym.h>
#include <fcitx-utils/utf8.h>
#include <fcitx-utils/event.h>
#include <sys/socket.h>
#include <fcntl.h>
#include <sys/un.h>
#include <unistd.h>
#include <pwd.h>
#include <cstddef>
#include <cstring>
#include <memory>
#include <vector>
#include <string>
#include <algorithm>
#include <cstdlib>
#include <cstdio>
static void dbg(const char* fmt, ...) __attribute__((format(printf,1,2)));
#include <cstdarg>
// VIKEY_DEBUG=1 logs to $XDG_RUNTIME_DIR/vikey-fcitx.log (private to the user, gone at logout). It holds what was typed.
static FILE* dbgOpen() {
    const char* d = getenv("XDG_RUNTIME_DIR"); if (!getenv("VIKEY_DEBUG") || !d) return nullptr;
    int fd = open((std::string(d) + "/vikey-fcitx.log").c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
    return fd < 0 ? nullptr : fdopen(fd, "a");
}
static void dbg(const char* fmt, ...) { static FILE* f = dbgOpen(); if (!f) return; va_list a; va_start(a, fmt); vfprintf(f, fmt, a); va_end(a); fputc(10, f); fflush(f); }
#include "Core.h"
#include "KeyMap.h"
#include "Replace.h"
#include "LotusMouse.h"
using namespace vikey;

namespace {
fcitx::InputContext* _ic = nullptr;   // the context with the focus
std::u32string _pre;                  // pre-edit (apps without surrounding text)
fcitx::Key _key;                      // the key being handled (re-sent by a restore)
bool _haveKey = false;

std::string utf8(const std::u32string& w) { std::string o; for (char32_t c : w) o += fcitx::utf8::UCS4ToUTF8(c); return o; }
// Wayland text-input (frontend wayland_v2): Chromium/Electron ignore delete_surrounding_text and GTK4 crashes on it
// when the app (Ghostty) shares no text, so only fcitx5's own DBus frontend (GTK/Qt im modules) gets delete + commit.
bool surroundingOk() { return _ic && _ic->frontendName() == "dbus" && _ic->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText) && _ic->surroundingText().isValid(); }
// Apps without usable surrounding text drop forwarded BackSpace on Wayland. There Vikey asks fcitx5-lotus-server (the
// Lotus uinput daemon, protocol of Lotus 3.5.10: one int32 = how many BackSpace taps) for real BackSpace keys: no
// pre-edit, so no underline. Without the server, or with VIKEY_PREEDIT=1, the last words stay as pre-edit instead.
const bool _forcePreedit = getenv("VIKEY_PREEDIT") && getenv("VIKEY_PREEDIT")[0] == '1';
int _kbFd = -1;
bool kbConnect() {
    if (_kbFd >= 0) return true;
    const passwd* pw = getpwuid(getuid()); if (!pw) return false;
    const std::string path = std::string("lotussocket-") + pw->pw_name + "-kb_socket";
    int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0); if (fd < 0) return false;
    sockaddr_un a{}; a.sun_family = AF_UNIX; memcpy(a.sun_path + 1, path.data(), std::min(path.size(), sizeof(a.sun_path) - 2));
    if (connect(fd, (sockaddr*)&a, (socklen_t)(offsetof(sockaddr_un, sun_path) + 1 + path.size())) == 0) { _kbFd = fd; return true; }
    close(fd); return false;
}
bool kbSend(int32_t n) {
    for (int i = 0; i < 2; i++) {
        if (!kbConnect()) return false;
        if (send(_kbFd, &n, sizeof(n), MSG_NOSIGNAL) == (ssize_t)sizeof(n)) return true;
        close(_kbFd); _kbFd = -1;
    }
    return false;
}
bool noSurr() { return _ic && !surroundingOk(); }
// Vikey's vFixRecommendBrowser (Mac/Windows front-ends): an address bar keeps its inline suggestion selected after the
// cursor, so the first BackSpace would only delete that suggestion ("hojc" -> "hoọc"). A throwaway U+202F typed first
// replaces the suggestion; one more BackSpace removes it. Browsers only (VIKEY_FIX_BROWSER=app,app overrides the list):
// in a terminal the extra character would reach the shell.
bool fixBrowser() {
    static const std::vector<std::string> apps = [] {
        const char* e = getenv("VIKEY_FIX_BROWSER");
        std::string l = e ? e : "ardia,google-chrome,chromium,brave,microsoft-edge,vivaldi,opera";
        std::vector<std::string> v; size_t i = 0;
        while (i <= l.size()) { size_t j = l.find(',', i); if (j == std::string::npos) j = l.size(); if (j > i) v.push_back(l.substr(i, j - i)); i = j + 1; }
        return v;
    }();
    if (!_ic || _ic->capabilityFlags().test(fcitx::CapabilityFlag::Password)) return false;
    std::string p = _ic->program(); const size_t c = p.find(':'); if (c != std::string::npos) p = p.substr(c + 1);
    for (const auto& a : apps) if (p.compare(0, a.size(), a) == 0) return true;
    return false;
}
bool uinputMode() { return !_forcePreedit && noSurr() && kbConnect(); }
bool preeditMode() { return noSurr() && _ic->capabilityFlags().test(fcitx::CapabilityFlag::Preedit) && !uinputMode(); }
// a replacement in flight: _delWant BackSpaces asked by the current key, _delLeft still to come back through fcitx5
// (the last one is the trigger: eaten, then _pending is committed and the keys typed meanwhile (_held) are replayed)
int _delWant = 0, _delLeft = 0;
bool _deleting = false;
fcitx::InputContext* _offIc = nullptr; uint64_t _offAt = 0;   // the context that just lost the focus, and when
std::u32string _pending, _delNeu;   // still to type; everything this replacement types (for _tail)
std::vector<fcitx::Key> _held;
// What the app shows before the cursor, as far as Vikey typed it: the BackSpace keys go only as far back as the
// text really changes (Lotus does the same), so "tieengs" deletes "êng", not "iêng".
replace::Tail _tail; replace::Step _step;
bool _clickAfter = false;   // a click came during a replacement: end the word once it is done
fcitx::TrackableObjectReference<fcitx::InputContext> _delIc;   // where the replacement started: its text goes there
void showPre() {
    if (!_ic) return;
    fcitx::Text t; if (!_pre.empty()) { t.append(utf8(_pre), fcitx::TextFormatFlag::NoFlag); t.setCursor((int)utf8(_pre).size()); }
    _ic->inputPanel().setClientPreedit(t);
    _ic->updatePreedit();
}
// When text was last committed. fcitx5 sends a commit only after the current key returns, while lotus-server's
// BackSpace leaves at once: a replacement starting right after a commit could delete before that text lands
// (ibus path, 15 ms typing: "Trees" -> "ees"). Such a replacement waits a moment first.
uint64_t _lastCommit = 0;
void commitRaw(const std::u32string& t) { if (_ic && !t.empty()) { _ic->commitString(utf8(t)); _lastCommit = fcitx::now(CLOCK_MONOTONIC); } }
void flushPre() { if (_pre.empty()) return; std::u32string t = _pre; _pre.clear(); commitRaw(t); showPre(); }   // commit, then clear: Chromium keeps a pre-edit cleared before the commit, so the text came twice (upstream #35)
void trimPre() {   // commit all but the last two words and the current one
    int seps = 0; size_t cut = std::u32string::npos;
    for (size_t i = _pre.size(); i-- > 0;) if (_pre[i] == U' ' || _pre[i] == U'\n' || _pre[i] == U'\t') { if (++seps == 3) { cut = i + 1; break; } }
    if (cut == std::u32string::npos) { if (_pre.size() <= 160) return; cut = _pre.size() - 80; }
    std::u32string head = _pre.substr(0, cut); _pre.erase(0, cut); commitRaw(head);
}
void sendKey(const fcitx::Key& k) { if (!_ic) return; _ic->forwardKey(k, false); _ic->forwardKey(k, true); }
void outBackspaces(int n) {
    if (!_ic || n <= 0) return;
    if (preeditMode()) { int k = std::min<int>(n, (int)_pre.size()); _pre.erase(_pre.size() - k); showPre(); return; }   // never delete committed text: a forwarded BackSpace becomes delete_surrounding_text on Wayland
    if (surroundingOk()) { _tail.erase(n); _ic->deleteSurroundingText(-n, n); return; }
    if (uinputMode()) {   // drop what is still waiting to be typed first, the rest needs real BackSpace keys
        while (n > 0 && !_pending.empty()) { _pending.pop_back(); n--; }
        _step.erase(_tail, n); _delWant += n; return;
    }
    dbg("drop %d BackSpace: no surrounding text, pre-edit or lotus-server", n);   // a forwarded BackSpace crashes GTK4 (Ghostty)
}
void outText(const std::u32string& t) {
    if (!_ic) return;
    if (preeditMode()) { _pre += t; trimPre(); showPre(); return; }
    flushPre();
    if (_delWant > 0 || _deleting) { _pending += t; return; }
    _tail.typed(t); commitRaw(t);
}
void outControlKey(Uint16 key, bool shift) {
    if (!_ic) return;
    flushPre();
    if (_haveKey) { sendKey(_key); return; }
    guint ks = keysymOf(key); if (!ks) return;
    sendKey(fcitx::Key((fcitx::KeySym)ks, shift ? fcitx::KeyStates(fcitx::KeyState::Shift) : fcitx::KeyStates()));
}
unsigned flagsOf(fcitx::KeyStates s) {
    unsigned f = 0;
    if (s.test(fcitx::KeyState::Shift)) f |= core::F_SHIFT; if (s.test(fcitx::KeyState::Ctrl)) f |= core::F_CONTROL;
    if (s.test(fcitx::KeyState::Alt)) f |= core::F_ALT; if (s.test(fcitx::KeyState::Super)) f |= core::F_WIN;
    if (s.test(fcitx::KeyState::CapsLock)) f |= core::F_CAPS; return f;
}
unsigned modBit(fcitx::KeySym s) {
    switch (s) {
    case FcitxKey_Shift_L: case FcitxKey_Shift_R: return core::F_SHIFT;
    case FcitxKey_Control_L: case FcitxKey_Control_R: return core::F_CONTROL;
    case FcitxKey_Alt_L: case FcitxKey_Alt_R: case FcitxKey_Meta_L: case FcitxKey_Meta_R: return core::F_ALT;
    case FcitxKey_Super_L: case FcitxKey_Super_R: return core::F_WIN;
    default: return 0;
    }
}
}

class VikeyEngine : public fcitx::InputMethodEngineV2 {
public:
    explicit VikeyEngine(fcitx::Instance* inst) : inst_(inst) {
        core::Output o;
        o.backspaces = outBackspaces; o.text = outText; o.controlKey = outControlKey;
        o.switchSound = [](int) {}; o.openEmoji = [] {};
        core::init(o);
        // a click anywhere may move the caret: the word being typed ends (Lotus's mouse socket, uinput mode only)
        if (!_forcePreedit) mouse_ = std::make_unique<LotusMouse>(inst_->eventLoop(), [] {
            dbg("mouse click deleting=%d", _deleting);
            if (_deleting) { _clickAfter = true; return; }
            core::click(); _tail.clear();
        });
    }
    ~VikeyEngine() override { core::shutdown(); }
    std::string subModeLabelImpl(const fcitx::InputMethodEntry&, fcitx::InputContext&) override { return core::language() == 1 ? "V" : "E"; }
    std::string subMode(const fcitx::InputMethodEntry&, fcitx::InputContext&) override { return core::language() == 1 ? "Tiếng Việt" : "English"; }
    void activate(const fcitx::InputMethodEntry&, fcitx::InputContextEvent& ev) override {
        // X11 Chromium/Electron (GTK IM over the ibus frontend) blurs and refocuses its context around every key:
        // the same context back at once is no new focus, so the word being typed stays
        const bool bounce = ev.inputContext() == _offIc && fcitx::now(CLOCK_MONOTONIC) - _offAt < 500000;
        _offIc = nullptr; _ic = ev.inputContext();
        dbg("activate prog=%s bounce=%d", _ic->program().c_str(), bounce);
        if (bounce) return;
        _pre.clear(); _tail.clear();
        core::pollSettingsFile();
        core::focusChanged(_ic->program(), _ic->program());
    }
    void deactivate(const fcitx::InputMethodEntry&, fcitx::InputContextEvent& ev) override {
        dbg("deactivate same=%d", ev.inputContext() == _ic);
        if (ev.inputContext() == _ic) { flushPre(); _offIc = _ic; _offAt = fcitx::now(CLOCK_MONOTONIC); }   // the word ends at the next activate, unless it is a bounce
    }
    void reset(const fcitx::InputMethodEntry&, fcitx::InputContextEvent& ev) override {
        dbg("reset same=%d type=%d deleting=%d", ev.inputContext() == _ic, (int)ev.type(), _deleting);
        if (ev.inputContext() == _ic) { flushPre(); core::click(); _tail.clear(); }
    }
    void keyEvent(const fcitx::InputMethodEntry&, fcitx::KeyEvent& ev) override {
        _ic = ev.inputContext();
        if (!_ic->capabilityFlags().test(fcitx::CapabilityFlag::Password)) dbg("keyEvent sym=%x rel=%d del=%d left=%d", ev.key().sym(), ev.isRelease(), _deleting, _delLeft);
        const fcitx::Key k = ev.rawKey().isModifier() ? ev.rawKey() : ev.key();
        const fcitx::KeySym sym = k.sym();
        const bool release = ev.isRelease();
        if (_deleting) {   // BackSpace now comes from lotus-server: all but the last reach the app, the last commits
            if (sym == FcitxKey_BackSpace) {
                if (release) return;
                if (--_delLeft > 0) return;
                ev.filterAndAccept(); settle(); return;
            }
            if (!release && !modBit(sym)) { _held.push_back(k); ev.filterAndAccept(); return; }   // typed meanwhile: replay after the commit
        }
        if (unsigned bit = modBit(sym)) {
            if (core::modifier(bit, !release)) { notifyLang(); ev.filterAndAccept(); }
            return;
        }
        if (release) { core::keyUp(engineKey(sym).key); return; }
        if (press(k)) ev.filterAndAccept();
    }
private:
    // one key press through the core; true = the key is eaten (the core typed it, or it waits behind a replacement)
    bool press(const fcitx::Key& k) {
        const fcitx::KeySym sym = k.sym();
        if (_ic->capabilityFlags().test(fcitx::CapabilityFlag::Password)) { core::otherKeyDown(); flushPre(); _tail.clear(); return false; }
        MappedKey m = engineKey(sym);
        if (m.key == KEY_EMPTY) { _tail.clear(); core::otherKeyDown(); flushPre(); if (fcitx::Key::keySymToUnicode(sym) >= 0x20) core::click(); return false; }
        unsigned flags = flagsOf(k.states());
        int lang = core::language();
        _key = k; _haveKey = true;
        bool consumed = core::keyDown(m.key, m.shift || (flags & core::F_SHIFT), flags);
        dbg("key sym=%x key=%d flags=%x consumed=%d lang=%d excl=%d pre=%d surr=%d uin=%d want=%d fe=%s prog=%s", sym, m.key, flags, consumed, core::language(), core::frontExcluded(), preeditMode(), surroundingOk(), uinputMode(), _delWant, std::string(_ic->frontendName()).c_str(), _ic->program().c_str());
        _haveKey = false;
        if (core::language() != lang) notifyLang();
        if (_delWant > 0) {   // the key itself must land after the replacement, not before it
            if (!consumed) { uint32_t ch = fcitx::Key::keySymToUnicode(sym); if (ch >= 0x20 && ch != 0x7F && !(flags & (core::F_CONTROL | core::F_ALT | core::F_WIN))) _pending += (char32_t)ch; else _held.insert(_held.begin(), k); }
            startDelete(); return true;
        }
        if (!consumed && core::frontExcluded()) { flushPre(); passThrough(sym, flags); return false; }
        if (!consumed && preeditMode()) {
            if (!(flags & (core::F_CONTROL | core::F_ALT | core::F_WIN))) {
                if (sym == FcitxKey_BackSpace && !_pre.empty()) { _pre.pop_back(); showPre(); return true; }
                uint32_t ch = fcitx::Key::keySymToUnicode(sym);
                if (ch >= 0x20 && ch != 0x7F && sym != FcitxKey_Return && sym != FcitxKey_KP_Enter && sym != FcitxKey_Tab) { _pre += (char32_t)ch; trimPre(); showPre(); return true; }
            }
            flushPre();
            return false;
        }
        if (!consumed) passThrough(sym, flags);
        return consumed;
    }
    // a key the app gets as it is: follow it in _tail
    static void passThrough(fcitx::KeySym sym, unsigned flags) {
        uint32_t ch = fcitx::Key::keySymToUnicode(sym);
        if (flags & (core::F_CONTROL | core::F_ALT | core::F_WIN)) _tail.clear();
        else if (sym == FcitxKey_BackSpace) _tail.erase(1);
        else if (ch >= 0x20 && ch != 0x7F && sym != FcitxKey_Return && sym != FcitxKey_KP_Enter && sym != FcitxKey_Tab) _tail.typed(std::u32string(1, (char32_t)ch));
        else _tail.clear();
    }
    void startDelete() {
        const int want = _delWant; _delWant = 0;
        _delNeu = _pending;
        const replace::Plan plan = _step.plan(_pending); _step = {};
        _pending = plan.text;
        int n = plan.backspaces;
        const bool empty = n > 0 && fixBrowser();
        if (empty) { _ic->commitString("\u202f"); n++; }
        const bool soon = fcitx::now(CLOCK_MONOTONIC) - _lastCommit < 30000;   // a commit may still be on its way
        dbg("replace want=%d send=%d empty=%d soon=%d", want, n, empty, soon);
        _delIc = _ic->watch();
        if (n == 0) { finishDelete(); return; }   // only new text: nothing to delete, no round trip
        _deleting = true; _delLeft = _delSent = n + 1;
        if (!empty && !soon) { sendDeletes(); return; }
        // fcitx5 sends the commit only after this key returns, but kbSend's first BackSpace leaves at once and would
        // reach the app before the U+202F ("được" -> "ợc" on X11). Send the BackSpaces a moment later; keys typed
        // meanwhile wait in _held as usual.
        wait_ = inst_->eventLoop().addTimeEvent(CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + _emptyWait * 1000, 0, [this](fcitx::EventSourceTime*, uint64_t) {
            if (_deleting) sendDeletes();   // wait_ is only replaced in startDelete, never inside this callback
            return true;
        });
    }
    const uint64_t _emptyWait = getenv("VIKEY_EMPTY_WAIT") ? strtoull(getenv("VIKEY_EMPTY_WAIT"), nullptr, 10) : 4;
    void sendDeletes() {
        if (!kbSend(_delSent)) { dbg("lotus-server unreachable, %d BackSpace lost", _delSent - 1); _delNeu.clear(); _tail.forget(); finishDelete(); return; }
        guard_ = inst_->eventLoop().addTimeEvent(CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + 400000, 0, [this](fcitx::EventSourceTime*, uint64_t) {
            if (_deleting) { dbg("trigger BackSpace never came, %d left", _delLeft); finishDelete(); }
            return true;
        });
    }
    // The BackSpaces reach the app as key events, the text as a text-input commit: two channels, and the commit can
    // overtake the last BackSpaces (Ghostty showed "vâậ" for "vậy"). Like Lotus's smooth mode, wait a little after the
    // trigger before committing; keys typed meanwhile still wait in _held.
    void settle() {
        const uint64_t ms = _settleBase + _settlePer * (uint64_t)_delSent;
        guard_ = inst_->eventLoop().addTimeEvent(CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + ms * 1000, 0, [this](fcitx::EventSourceTime*, uint64_t) {
            if (_deleting) finishDelete();
            return true;
        });
    }
    const uint64_t _settleBase = getenv("VIKEY_SETTLE_BASE") ? strtoull(getenv("VIKEY_SETTLE_BASE"), nullptr, 10) : 1;
    const uint64_t _settlePer = getenv("VIKEY_SETTLE_PER") ? strtoull(getenv("VIKEY_SETTLE_PER"), nullptr, 10) : 1;
    int _delSent = 0;
    void finishDelete() {
        _deleting = false; _delLeft = 0; spent_ = std::move(guard_);   // may be the timer running this: freed later
        fcitx::InputContext* to = _delIc.get(); _delIc.unwatch();
        if (!to) to = _ic;
        if (to && !_pending.empty()) { to->commitString(utf8(_pending)); _lastCommit = fcitx::now(CLOCK_MONOTONIC); }
        _pending.clear(); _tail.typed(_delNeu); _delNeu.clear();
        if (_clickAfter) { _clickAfter = false; core::click(); _tail.clear(); }
        std::vector<fcitx::Key> held; held.swap(_held);
        for (size_t i = 0; i < held.size(); i++) {
            if (_deleting) { _held.insert(_held.end(), held.begin() + i, held.end()); return; }
            if (!_ic || press(held[i])) continue;
            uint32_t ch = fcitx::Key::keySymToUnicode(held[i].sym());   // not eaten: deliver it now, in order
            if (ch >= 0x20 && ch != 0x7F && !held[i].states().testAny(fcitx::KeyStates{fcitx::KeyState::Ctrl, fcitx::KeyState::Alt, fcitx::KeyState::Super})) { _ic->commitString(fcitx::utf8::UCS4ToUTF8(ch)); _lastCommit = fcitx::now(CLOCK_MONOTONIC); _tail.typed(std::u32string(1, (char32_t)ch)); }
            else { sendKey(held[i]); _tail.clear(); }
        }
    }
    std::unique_ptr<fcitx::EventSourceTime> guard_, spent_, wait_;
    void notifyLang() {
        if (!_ic) return;
        _ic->updateUserInterface(fcitx::UserInterfaceComponent::StatusArea);
        inst_->showCustomInputMethodInformation(_ic, core::language() == 1 ? "V · Tiếng Việt" : "E · English");
    }
    fcitx::Instance* inst_;
    std::unique_ptr<LotusMouse> mouse_;
};

class VikeyFactory : public fcitx::AddonFactory {
    fcitx::AddonInstance* create(fcitx::AddonManager* m) override { return new VikeyEngine(m->instance()); }
};
FCITX_ADDON_FACTORY(VikeyFactory);
