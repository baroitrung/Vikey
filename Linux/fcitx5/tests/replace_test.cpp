// Unit test for Replace.h. Build from Linux/fcitx5:
//   g++ -std=c++20 -Wall -O1 -I. tests/replace_test.cpp -o replace_test && ./replace_test
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include "Replace.h"

using namespace vikey::replace;

static void plan(const std::u32string& old, const std::u32string& neu, int bs, const std::u32string& text) {
    Plan p = minimal(old, neu);
    assert(p.backspaces == bs);
    assert(p.text == text);
}

int main() {
    // minimal(): only the differing tail is deleted and retyped
    plan(U"iêng", U"iếng", 3, U"ếng");        // "tieeng" + "s": the "i" stays
    plan(U"ươ", U"ượ", 1, U"ợ");               // the "ư" stays
    plan(U"abc", U"abc", 0, U"");               // nothing changes
    plan(U"abc", U"xyz", 3, U"xyz");            // no common start
    plan(U"", U"a", 0, U"a");                   // nothing to delete
    plan(U"ab", U"abcd", 0, U"cd");             // old is a prefix of neu
    plan(U"abcd", U"ab", 2, U"");               // neu is a prefix of old
    plan(U"iếng", U"ieengs", 3, U"eengs");      // English restore: "tiếng" + "s" again gives back "tieengs"

    // Tail: what we typed, capped at 64
    Tail t;
    assert(!t.known);
    t.clear();
    assert(t.known && t.s.empty());
    std::u32string many(100, U'a');
    many += U"xyz";
    t.typed(many);
    assert(t.s.size() == Tail::cap);
    assert(t.s.substr(Tail::cap - 3) == U"xyz");

    // erase(): known chars come back, in order
    t.clear();
    t.typed(U"tiêng");
    auto r = t.erase(4);
    assert(r && *r == U"iêng" && t.s == U"t" && t.known);
    assert(t.erase(0) == std::u32string());

    // erase() past what we know: nullopt, and the tail is no longer trusted
    r = t.erase(2);
    assert(!r && !t.known && t.s.empty());
    t.typed(U"ab");
    assert(!t.erase(1));                        // still unknown until clear()

    // forget(): a click or focus change
    t.clear(); t.typed(U"abc"); t.forget();
    assert(!t.known && t.s.empty() && !t.erase(1));

    // a user BackSpace that passes through: erase(1), result ignored
    t.clear(); t.typed(U"ab"); (void)t.erase(1);
    assert(t.s == U"a" && t.known);

    // Step: several core deletes in one key compose, later ones go in front
    t.clear(); t.typed(U"tiêng");
    Step st;
    st.erase(t, 2);                             // "ng"
    st.erase(t, 2);                             // "iê"
    assert(st.n == 4 && st.old && *st.old == U"iêng");
    Plan p = st.plan(U"iếng");
    assert(p.backspaces == 3 && p.text == U"ếng");
    t.typed(U"iếng");
    assert(t.s == U"tiếng");

    // Step with an unknown part: fall back to the core's full count
    t.forget(); t.typed(U"ươ");
    Step su;
    su.erase(t, 2);
    p = su.plan(U"ượ");
    assert(!su.old && p.backspaces == 2 && p.text == U"ượ");

    // known is sticky: after forget(), typing alone does not make the tail trusted again, so no saving until clear()
    t.forget(); t.typed(U"tiêng");
    Step sv;
    sv.erase(t, 4);
    p = sv.plan(U"iếng");
    assert(p.backspaces == 4 && p.text == U"iếng");

    // autofillSelected(): Chromium inline autocomplete
    const std::u32string url = U"vietnamnet.vn";
    assert(autofillSelected(url, 3, 13, U"vie"));            // "vie" typed, "tnamnet.vn" selected
    assert(autofillSelected(url, 3, 13, U"e"));              // tail shorter than the typed text
    assert(!autofillSelected(url, 3, 3, U"vie"));            // no selection
    assert(autofillSelected(url, 13, 3, U"vie"));            // caret at the end of the selection (a web page's setSelectionRange)
    assert(!autofillSelected(url, 3, 13, U"vix"));           // tail mismatch
    assert(!autofillSelected(url, 3, 13, U""));              // empty tail
    assert(!autofillSelected(url, 3, 13, U"xvie"));          // tail longer than what is before the cursor
    assert(!autofillSelected(url, 3, 20, U"vie"));           // anchor past the end
    assert(!autofillSelected(U"vie\nnext line", 3, 12, U"vie"));   // ghost text in a multi-line editor
    assert(autofillSelected(U"vietnam\nx", 3, 7, U"vie"));         // a newline after the selection is fine

    std::puts("PASS");
    return 0;
}
