// Replace.h: delete only what really changes when Vikey replaces text with real BackSpace keys (lotus-server).
// The core asks to delete more than it must ("iêng" -> "iếng" deletes 4), and every extra BackSpace is one more
// chance to race the app. Like Lotus (compareAndSplitStrings), keep the common start and delete only the tail.
// Pure helpers, no fcitx5: tested by tests/replace_test.cpp.
#pragma once
#include <algorithm>
#include <optional>
#include <string>

namespace vikey::replace {

// What the app is believed to show just before the cursor: the last chars typed or committed through Vikey.
struct Tail {
    static constexpr size_t cap = 64;   // a word or two is all a replacement ever touches
    std::u32string s;
    bool known = false;   // false: s may not match the app (after a click, a focus change, an unknown key)

    void clear() { s.clear(); known = true; }    // a fresh empty context, tracked from here on
    void forget() { s.clear(); known = false; }  // we lost track: replacements fall back to the core's full count

    // The app got t (a commit, or a raw key passed through). Only the last cap chars are kept.
    void typed(const std::u32string& t) {
        s += t;
        if (s.size() > cap) s.erase(0, s.size() - cap);
    }

    // n chars before the cursor go away. Returns them when we are sure what they were, else nullopt (and from then
    // on known = false, since s no longer reaches back far enough). A user BackSpace that passes through to the app
    // is just erase(1) with the result ignored.
    std::optional<std::u32string> erase(int n) {
        if (n <= 0) return std::u32string();
        size_t k = static_cast<size_t>(n);
        if (!known || s.size() < k) {
            s.erase(s.size() - std::min(k, s.size()));
            known = false;
            return std::nullopt;
        }
        std::u32string out = s.substr(s.size() - k);
        s.erase(s.size() - k);
        return out;
    }
};

// How many BackSpace keys are really needed, and what to type after them.
struct Plan { int backspaces; std::u32string text; };

// old: the chars the core deletes, neu: the chars it types instead. The common start stays in the app.
inline Plan minimal(const std::u32string& old, const std::u32string& neu) {
    size_t p = 0;
    while (p < old.size() && p < neu.size() && old[p] == neu[p]) p++;
    return {static_cast<int>(old.size() - p), neu.substr(p)};
}

// One keystroke's replacement. The core may delete in several calls before it types: each later call removes chars
// further left, so they go in front of what is already collected. Call erase() for every core delete of this key,
// then plan(neu) once with everything the key types. Afterwards the app shows the old tail minus old plus neu, so
// the caller does tail.typed(neu) (the full neu, not plan.text).
struct Step {
    int n = 0;                                   // what the core asked to delete, in chars
    std::optional<std::u32string> old = U"";     // nullopt once any part is unknown

    void erase(Tail& t, int k) {
        if (k <= 0) return;
        n += k;
        auto r = t.erase(k);
        if (r && old) old = *r + *old;
        else old.reset();
    }
    Plan plan(const std::u32string& neu) const { return old ? minimal(*old, neu) : Plan{n, neu}; }
};

// Chromium address bars autocomplete inline: the suggested end is selected after the cursor, so the first BackSpace
// only removes the selection. True when text (UTF-32) has a selection from the cursor to the right without a line
// break (a multi-line editor's ghost text is not this), and the text before the cursor ends with tail (non-empty,
// so we know it is our own typing). Then send one extra BackSpace first.
// The selection's direction varies (a web page's setSelectionRange keeps the caret at the end), so only its span counts.
inline bool autofillSelected(const std::u32string& text, unsigned cursor, unsigned anchor, const std::u32string& tail) {
    const unsigned lo = std::min(cursor, anchor), hi = std::max(cursor, anchor);
    if (tail.empty() || hi == lo || hi > text.size()) return false;
    if (text.find(U'\n', lo) < hi) return false;
    if (lo < tail.size()) return false;
    return text.compare(lo - tail.size(), tail.size(), tail) == 0;
}

}  // namespace vikey::replace
