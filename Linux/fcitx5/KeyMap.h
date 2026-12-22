// X keysyms (what IBus hands the engine) -> the engine's key codes (Engine/platforms/mac.h) + shift.
// Letters follow the active layout already (keysym 'a' is wherever the layout puts it).
#pragma once
#include <fcitx-utils/keysym.h>
#include <cstdint>
typedef uint32_t guint;
#include "Engine.h"
namespace vikey {
struct MappedKey { Uint16 key; bool shift; };
inline MappedKey engineKey(guint keyval) {
    if (keyval >= FcitxKey_a && keyval <= FcitxKey_z) { static const Uint16 L[] = {KEY_A,KEY_B,KEY_C,KEY_D,KEY_E,KEY_F,KEY_G,KEY_H,KEY_I,KEY_J,KEY_K,KEY_L,KEY_M,KEY_N,KEY_O,KEY_P,KEY_Q,KEY_R,KEY_S,KEY_T,KEY_U,KEY_V,KEY_W,KEY_X,KEY_Y,KEY_Z}; return {L[keyval - FcitxKey_a], false}; }
    if (keyval >= FcitxKey_A && keyval <= FcitxKey_Z) { static const Uint16 L[] = {KEY_A,KEY_B,KEY_C,KEY_D,KEY_E,KEY_F,KEY_G,KEY_H,KEY_I,KEY_J,KEY_K,KEY_L,KEY_M,KEY_N,KEY_O,KEY_P,KEY_Q,KEY_R,KEY_S,KEY_T,KEY_U,KEY_V,KEY_W,KEY_X,KEY_Y,KEY_Z}; return {L[keyval - FcitxKey_A], true}; }
    switch (keyval) {
        case FcitxKey_0: return {KEY_0, false}; case FcitxKey_1: return {KEY_1, false}; case FcitxKey_2: return {KEY_2, false}; case FcitxKey_3: return {KEY_3, false}; case FcitxKey_4: return {KEY_4, false};
        case FcitxKey_5: return {KEY_5, false}; case FcitxKey_6: return {KEY_6, false}; case FcitxKey_7: return {KEY_7, false}; case FcitxKey_8: return {KEY_8, false}; case FcitxKey_9: return {KEY_9, false};
        case FcitxKey_parenright: return {KEY_0, true}; case FcitxKey_exclam: return {KEY_1, true}; case FcitxKey_at: return {KEY_2, true}; case FcitxKey_numbersign: return {KEY_3, true}; case FcitxKey_dollar: return {KEY_4, true};
        case FcitxKey_percent: return {KEY_5, true}; case FcitxKey_asciicircum: return {KEY_6, true}; case FcitxKey_ampersand: return {KEY_7, true}; case FcitxKey_asterisk: return {KEY_8, true}; case FcitxKey_parenleft: return {KEY_9, true};
        // numpad digits (Num Lock on) are digits like the top row ("5trawm" -> "5trăm" works the same, D33)
        case FcitxKey_KP_0: return {KEY_0, false}; case FcitxKey_KP_1: return {KEY_1, false}; case FcitxKey_KP_2: return {KEY_2, false}; case FcitxKey_KP_3: return {KEY_3, false}; case FcitxKey_KP_4: return {KEY_4, false};
        case FcitxKey_KP_5: return {KEY_5, false}; case FcitxKey_KP_6: return {KEY_6, false}; case FcitxKey_KP_7: return {KEY_7, false}; case FcitxKey_KP_8: return {KEY_8, false}; case FcitxKey_KP_9: return {KEY_9, false};
        case FcitxKey_space: return {KEY_SPACE, false};
        case FcitxKey_Return: return {KEY_RETURN, false}; case FcitxKey_KP_Enter: return {KEY_ENTER, false};
        case FcitxKey_BackSpace: return {KEY_DELETE, false};
        case FcitxKey_Tab: case FcitxKey_ISO_Left_Tab: return {KEY_TAB, false};
        case FcitxKey_Escape: return {KEY_ESC, false};
        case FcitxKey_Left: return {KEY_LEFT, false}; case FcitxKey_Right: return {KEY_RIGHT, false}; case FcitxKey_Up: return {KEY_UP, false}; case FcitxKey_Down: return {KEY_DOWN, false};
        case FcitxKey_semicolon: return {KEY_SEMICOLON, false}; case FcitxKey_colon: return {KEY_SEMICOLON, true};
        case FcitxKey_slash: return {KEY_SLASH, false}; case FcitxKey_question: return {KEY_SLASH, true};
        case FcitxKey_grave: return {KEY_BACKQUOTE, false}; case FcitxKey_asciitilde: return {KEY_BACKQUOTE, true};
        case FcitxKey_bracketleft: return {KEY_LEFT_BRACKET, false}; case FcitxKey_braceleft: return {KEY_LEFT_BRACKET, true};
        case FcitxKey_bracketright: return {KEY_RIGHT_BRACKET, false}; case FcitxKey_braceright: return {KEY_RIGHT_BRACKET, true};
        case FcitxKey_backslash: return {KEY_BACK_SLASH, false}; case FcitxKey_bar: return {KEY_BACK_SLASH, true};
        case FcitxKey_apostrophe: return {KEY_QUOTE, false}; case FcitxKey_quotedbl: return {KEY_QUOTE, true};
        case FcitxKey_comma: return {KEY_COMMA, false}; case FcitxKey_less: return {KEY_COMMA, true};
        case FcitxKey_period: return {KEY_DOT, false}; case FcitxKey_greater: return {KEY_DOT, true};
        case FcitxKey_minus: return {KEY_MINUS, false}; case FcitxKey_underscore: return {KEY_MINUS, true};
        case FcitxKey_equal: return {KEY_EQUALS, false}; case FcitxKey_plus: return {KEY_EQUALS, true};
        // word breaks the engine has no code for: act like Esc
        case FcitxKey_Insert: case FcitxKey_Home: case FcitxKey_End: case FcitxKey_Delete: case FcitxKey_Page_Up: case FcitxKey_Page_Down:
        case FcitxKey_Print: case FcitxKey_Num_Lock: case FcitxKey_Scroll_Lock: case FcitxKey_KP_Home: case FcitxKey_KP_End: case FcitxKey_KP_Delete:
            return {KEY_ESC, false};
        default: return {KEY_EMPTY, false};
    }
}
inline bool isModifierKeysym(guint k) {
    return k == FcitxKey_Shift_L || k == FcitxKey_Shift_R || k == FcitxKey_Control_L || k == FcitxKey_Control_R || k == FcitxKey_Alt_L || k == FcitxKey_Alt_R ||
           k == FcitxKey_Meta_L || k == FcitxKey_Meta_R || k == FcitxKey_Super_L || k == FcitxKey_Super_R || k == FcitxKey_Caps_Lock || k == FcitxKey_ISO_Level3_Shift;
}
/// The keysym that types this engine key (for re-sending a control key after a restore).
inline guint keysymOf(Uint16 key) {
    switch (key) { case KEY_RETURN: return FcitxKey_Return; case KEY_ENTER: return FcitxKey_KP_Enter; case KEY_TAB: return FcitxKey_Tab; case KEY_ESC: return FcitxKey_Escape;
                   case KEY_SPACE: return FcitxKey_space; case KEY_LEFT: return FcitxKey_Left; case KEY_RIGHT: return FcitxKey_Right; case KEY_UP: return FcitxKey_Up; case KEY_DOWN: return FcitxKey_Down; default: return 0; }
}
}
