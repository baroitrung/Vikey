// coretest: the Vikey core with a perfect text sink. coretest "keys" ... prints one line "out=<text>" per argument
// (the same core across arguments, like the live session; \\e is Escape and clears the text, like the test windows). \b in a key string is BackSpace.
// OVERLAP=1 releases the previous key after the next goes down (fast typing); SLOW=1 types slowly.
#include "Core.h"
#include "KeyMap.h"
#include <cstdio>
#include <string>
#include <cstdlib>
#include <unistd.h>
using namespace vikey;
static std::u32string buf;
static std::string utf8(const std::u32string& b) { std::string out; for (char32_t ch : b) { if (ch < 0x80) out += (char)ch; else if (ch < 0x800) { out += (char)(0xC0|(ch>>6)); out += (char)(0x80|(ch&0x3F)); } else { out += (char)(0xE0|(ch>>12)); out += (char)(0x80|((ch>>6)&0x3F)); out += (char)(0x80|(ch&0x3F)); } } return out; }
int main(int argc, char** argv) {
    core::Output o;
    o.backspaces = [](int n){ for (int i=0;i<n && !buf.empty();i++) buf.pop_back(); if (getenv("TRACE")) printf("[bs %d]", n); };
    o.text = [](const std::u32string& t){ buf += t; if (getenv("TRACE")) printf("[txt %s]", utf8(t).c_str()); };
    o.controlKey = [](Uint16, bool){ };
    o.switchSound = [](int){}; o.openEmoji = []{};
    core::init(o);
    if (getenv("APP")) core::focusChanged(getenv("APP"), getenv("APP"));
    for (int a = 1; a < argc; a++) {
        buf.clear();
        static int prevKey = -1;
        for (const char* p = argv[a]; *p; p++) {
            guint ks = (guint)(unsigned char)*p; if (*p == ' ') ks = FcitxKey_space;
            if (*p == '\\' && p[1] == 'b') { ks = FcitxKey_BackSpace; p++; }
            else if (*p == '\\' && p[1] == 'e') { ks = FcitxKey_Escape; p++; buf.clear(); }
            MappedKey m = engineKey(ks);
            bool c = core::keyDown(m.key, m.shift, m.shift ? core::F_SHIFT : 0);
            if (!c && ks != FcitxKey_Escape) { if (ks == FcitxKey_BackSpace) { if (!buf.empty()) buf.pop_back(); } else buf += (char32_t)ks; }
            if (getenv("SLOW")) usleep(150000);
            if (getenv("OVERLAP")) { if (prevKey >= 0) core::keyUp(prevKey); prevKey = m.key; } else core::keyUp(m.key);
        }
        printf("out=%s\n", utf8(buf).c_str());
    }
}
