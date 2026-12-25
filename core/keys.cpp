#include "keys.h"

#include <cstring>

const Place kPlaces[NK_SPOTS] = {
    {0, 0, 1}, {1, 0, 1}, {2, 0, 1}, {3, 0, 1}, {4, 0, 1}, {5, 0, 1}, {6, 0, 1}, {7, 0, 1}, {8, 0, 1}, {9, 0, 1}, {10, 0, 1.25f},
    {0, 1, 1.25f}, {1.25f, 1, 1}, {2.25f, 1, 1}, {3.25f, 1, 1}, {4.25f, 1, 1}, {5.25f, 1, 1}, {6.25f, 1, 1}, {7.25f, 1, 1}, {8.25f, 1, 1}, {9.25f, 1, 2},
    {0, 2, 0.75f}, {0.75f, 2, 1}, {1.75f, 2, 1}, {2.75f, 2, 1}, {3.75f, 2, 1}, {4.75f, 2, 1}, {5.75f, 2, 1}, {6.75f, 2, 1}, {7.75f, 2, 1}, {8.75f, 2, 1}, {9.75f, 2, 1.5f},
    {0, 3, 2.5f}, {2.5f, 3, 6.25f}, {8.75f, 3, 2.5f},
};

namespace {
// Key codes name places on the keyboard, not letters, so Korean, Japanese and European layouts need nothing special:
// whatever a key types, the same place goes down. A key the small keyboard does not have lands on the nearest one:
// the number and function rows on the row below them, punctuation on the last key of its row, the keypad on the
// keys that sit in the same pattern.
struct Entry { short code; Spot spot; };

// Virtual key codes, HIToolbox/Events.h.
constexpr Entry kMac[] = {
    {0x0C, AT_Q}, {0x0D, AT_W}, {0x0E, AT_E}, {0x0F, AT_R}, {0x11, AT_T}, {0x10, AT_Y}, {0x20, AT_U}, {0x22, AT_I}, {0x1F, AT_O}, {0x23, AT_P},
    {0x00, AT_A}, {0x01, AT_S}, {0x02, AT_D}, {0x03, AT_F}, {0x05, AT_G}, {0x04, AT_H}, {0x26, AT_J}, {0x28, AT_K}, {0x25, AT_L},
    {0x06, AT_Z}, {0x07, AT_X}, {0x08, AT_C}, {0x09, AT_V}, {0x0B, AT_B}, {0x2D, AT_N}, {0x2E, AT_M}, {0x2B, AT_COMMA}, {0x2F, AT_DOT},
    {0x31, AT_SPACE}, {0x24, AT_ENTER}, {0x4C, AT_ENTER}, {0x33, AT_BACK}, {0x75, AT_BACK},
    // 1 to 0, - =
    {0x12, AT_Q}, {0x13, AT_W}, {0x14, AT_E}, {0x15, AT_R}, {0x17, AT_T}, {0x16, AT_Y}, {0x1A, AT_U}, {0x1C, AT_I}, {0x19, AT_O}, {0x1D, AT_P}, {0x1B, AT_P}, {0x18, AT_P},
    // F1 to F12, F13 to F20
    {0x7A, AT_Q}, {0x78, AT_W}, {0x63, AT_E}, {0x76, AT_R}, {0x60, AT_T}, {0x61, AT_Y}, {0x62, AT_U}, {0x64, AT_I}, {0x65, AT_O}, {0x6D, AT_P}, {0x67, AT_P}, {0x6F, AT_P},
    {0x69, AT_P}, {0x6B, AT_P}, {0x71, AT_P}, {0x6A, AT_P}, {0x40, AT_P}, {0x4F, AT_P}, {0x50, AT_P}, {0x5A, AT_P},
    // escape, tab, caps lock; [ ] \ and yen; ; '; / and the Japanese underscore
    {0x35, AT_Q}, {0x30, AT_Q}, {0x39, AT_A}, {0x21, AT_P}, {0x1E, AT_P}, {0x2A, AT_P}, {0x5D, AT_P}, {0x29, AT_L}, {0x27, AT_L}, {0x2C, AT_DOT}, {0x5E, AT_DOT},
    // shift, then what is left and right of the space bar
    {0x38, AT_SHIFT}, {0x3C, AT_SHIFT_R}, {0x3B, AT_PAW}, {0x3A, AT_PAW}, {0x37, AT_PAW}, {0x3F, AT_PAW}, {0x36, AT_PAW_R}, {0x3D, AT_PAW_R}, {0x3E, AT_PAW_R}, {0x68, AT_PAW_R},
    // arrows, help, home, end, page up, page down, menu
    {0x7B, AT_PAW_R}, {0x7C, AT_PAW_R}, {0x7D, AT_PAW_R}, {0x7E, AT_PAW_R}, {0x72, AT_PAW_R}, {0x73, AT_PAW_R}, {0x77, AT_PAW_R}, {0x74, AT_PAW_R}, {0x79, AT_PAW_R}, {0x6E, AT_PAW_R},
    // keypad: clear = / *, 7 8 9 -, 4 5 6 +, 1 2 3, 0 . and the Japanese comma
    {0x47, AT_I}, {0x51, AT_O}, {0x4B, AT_P}, {0x43, AT_P}, {0x59, AT_I}, {0x5B, AT_O}, {0x5C, AT_P}, {0x4E, AT_P}, {0x56, AT_J}, {0x57, AT_K}, {0x58, AT_L}, {0x45, AT_L},
    {0x53, AT_M}, {0x54, AT_COMMA}, {0x55, AT_DOT}, {0x52, AT_PAW_R}, {0x41, AT_PAW_R}, {0x5F, AT_PAW_R},
};

// Set 1 scan codes, "Keyboard Input Overview" in the Windows documentation.
constexpr Entry kWindows[] = {
    {0x10, AT_Q}, {0x11, AT_W}, {0x12, AT_E}, {0x13, AT_R}, {0x14, AT_T}, {0x15, AT_Y}, {0x16, AT_U}, {0x17, AT_I}, {0x18, AT_O}, {0x19, AT_P},
    {0x1E, AT_A}, {0x1F, AT_S}, {0x20, AT_D}, {0x21, AT_F}, {0x22, AT_G}, {0x23, AT_H}, {0x24, AT_J}, {0x25, AT_K}, {0x26, AT_L},
    {0x2C, AT_Z}, {0x2D, AT_X}, {0x2E, AT_C}, {0x2F, AT_V}, {0x30, AT_B}, {0x31, AT_N}, {0x32, AT_M}, {0x33, AT_COMMA}, {0x34, AT_DOT},
    {0x39, AT_SPACE}, {0x1C, AT_ENTER}, {0x0E, AT_BACK},
    // 1 to 0, - =
    {0x02, AT_Q}, {0x03, AT_W}, {0x04, AT_E}, {0x05, AT_R}, {0x06, AT_T}, {0x07, AT_Y}, {0x08, AT_U}, {0x09, AT_I}, {0x0A, AT_O}, {0x0B, AT_P}, {0x0C, AT_P}, {0x0D, AT_P},
    // F1 to F12, F13 to F24
    {0x3B, AT_Q}, {0x3C, AT_W}, {0x3D, AT_E}, {0x3E, AT_R}, {0x3F, AT_T}, {0x40, AT_Y}, {0x41, AT_U}, {0x42, AT_I}, {0x43, AT_O}, {0x44, AT_P}, {0x57, AT_P}, {0x58, AT_P},
    {0x64, AT_P}, {0x65, AT_P}, {0x66, AT_P}, {0x67, AT_P}, {0x68, AT_P}, {0x69, AT_P}, {0x6A, AT_P}, {0x6B, AT_P}, {0x6C, AT_P}, {0x6D, AT_P}, {0x6E, AT_P}, {0x76, AT_P},
    // escape, ` and hankaku/zenkaku, tab, caps lock; [ ] \ and yen; ; '; / and the Japanese backslash; the extra key by the left shift
    {0x01, AT_Q}, {0x29, AT_Q}, {0x0F, AT_Q}, {0x3A, AT_A}, {0x1A, AT_P}, {0x1B, AT_P}, {0x2B, AT_P}, {0x7D, AT_P}, {0x27, AT_L}, {0x28, AT_L}, {0x35, AT_DOT}, {0x73, AT_DOT}, {0x56, AT_Z},
    // shift; control, alt, muhenkan; henkan, kana, hangul, hanja
    {0x2A, AT_SHIFT}, {0x36, AT_SHIFT_R}, {0x1D, AT_PAW}, {0x38, AT_PAW}, {0x7B, AT_PAW}, {0x79, AT_PAW_R}, {0x70, AT_PAW_R}, {0x72, AT_PAW_R}, {0x71, AT_PAW_R},
    // scroll lock; keypad: num lock *, 7 8 9 -, 4 5 6 +, 1 2 3, 0 . = and the Brazilian comma
    {0x46, AT_P}, {0x45, AT_I}, {0x37, AT_P}, {0x47, AT_I}, {0x48, AT_O}, {0x49, AT_P}, {0x4A, AT_P}, {0x4B, AT_J}, {0x4C, AT_K}, {0x4D, AT_L}, {0x4E, AT_L},
    {0x4F, AT_M}, {0x50, AT_COMMA}, {0x51, AT_DOT}, {0x52, AT_PAW_R}, {0x53, AT_PAW_R}, {0x59, AT_P}, {0x7E, AT_PAW_R},
};
// The same with the E0 prefix: keypad enter and /, delete, print screen, pause; right control and alt, Windows and menu
// keys; insert, home, end, page up, page down, arrows.
constexpr Entry kWindowsE0[] = {
    {0x1C, AT_ENTER}, {0x35, AT_O}, {0x53, AT_BACK}, {0x37, AT_P}, {0x46, AT_P}, {0x1D, AT_PAW_R}, {0x38, AT_PAW_R}, {0x5B, AT_PAW}, {0x5C, AT_PAW_R}, {0x5D, AT_PAW_R},
    {0x52, AT_PAW_R}, {0x47, AT_PAW_R}, {0x4F, AT_PAW_R}, {0x49, AT_PAW_R}, {0x51, AT_PAW_R}, {0x48, AT_PAW_R}, {0x4B, AT_PAW_R}, {0x4D, AT_PAW_R}, {0x50, AT_PAW_R},
};

// What to show for the keys that type no letter. Whatever types one is left to the layout in use, which the apps look up.
struct Name { short code; const char *name; };
constexpr Name kMacNames[] = {
    {0x24, "↵"}, {0x4C, "↵"}, {0x30, "⇥"}, {0x31, "␣"}, {0x33, "⌫"}, {0x75, "⌦"}, {0x35, "ESC"}, {0x39, "⇪"}, {0x38, "⇧"}, {0x3C, "⇧"}, {0x3B, "⌃"}, {0x3E, "⌃"},
    {0x3A, "⌥"}, {0x3D, "⌥"}, {0x37, "⌘"}, {0x36, "⌘"}, {0x3F, "Fn"}, {0x7B, "←"}, {0x7C, "→"}, {0x7D, "↓"}, {0x7E, "↑"}, {0x73, "↖"}, {0x77, "↘"}, {0x74, "⇞"}, {0x79, "⇟"},
    {0x72, "INS"}, {0x6E, "☰"}, {0x47, "CLR"},
    {0x7A, "F1"}, {0x78, "F2"}, {0x63, "F3"}, {0x76, "F4"}, {0x60, "F5"}, {0x61, "F6"}, {0x62, "F7"}, {0x64, "F8"}, {0x65, "F9"}, {0x6D, "F10"}, {0x67, "F11"}, {0x6F, "F12"},
    {0x69, "F13"}, {0x6B, "F14"}, {0x71, "F15"}, {0x6A, "F16"}, {0x40, "F17"}, {0x4F, "F18"}, {0x50, "F19"}, {0x5A, "F20"},
};
// Without and with the E0 prefix, which is added as 0x100. The keypad is here because its codes alone do not tell digits from arrows.
constexpr Name kWindowsNames[] = {
    {0x1C, "↵"}, {0x11C, "↵"}, {0x0F, "TAB"}, {0x39, "␣"}, {0x0E, "BK"}, {0x153, "DEL"}, {0x01, "ESC"}, {0x3A, "CAP"}, {0x2A, "⇧"}, {0x36, "⇧"}, {0x1D, "CTL"}, {0x11D, "CTL"},
    {0x38, "ALT"}, {0x138, "ALT"}, {0x15B, "WIN"}, {0x15C, "WIN"}, {0x15D, "☰"}, {0x14B, "←"}, {0x14D, "→"}, {0x150, "↓"}, {0x148, "↑"}, {0x147, "↖"}, {0x14F, "↘"},
    {0x149, "⇞"}, {0x151, "⇟"}, {0x152, "INS"}, {0x137, "PRT"}, {0x146, "BRK"}, {0x46, "SCR"}, {0x45, "NUM"}, {0x72, "한/영"}, {0x71, "한자"},
    {0x70, "かな"}, {0x79, "変換"}, {0x7B, "無変換"},
    {0x47, "7"}, {0x48, "8"}, {0x49, "9"}, {0x4A, "-"}, {0x4B, "4"}, {0x4C, "5"}, {0x4D, "6"}, {0x4E, "+"}, {0x4F, "1"}, {0x50, "2"}, {0x51, "3"}, {0x52, "0"}, {0x53, "."},
    {0x37, "*"}, {0x135, "/"}, {0x59, "="},
    {0x3B, "F1"}, {0x3C, "F2"}, {0x3D, "F3"}, {0x3E, "F4"}, {0x3F, "F5"}, {0x40, "F6"}, {0x41, "F7"}, {0x42, "F8"}, {0x43, "F9"}, {0x44, "F10"}, {0x57, "F11"}, {0x58, "F12"},
    {0x64, "F13"}, {0x65, "F14"}, {0x66, "F15"}, {0x67, "F16"}, {0x68, "F17"}, {0x69, "F18"}, {0x6A, "F19"}, {0x6B, "F20"}, {0x6C, "F21"}, {0x6D, "F22"}, {0x6E, "F23"}, {0x76, "F24"},
};
template <size_t N> const char *nameOf(const Name (&table)[N], int code) {
    for (const Name &n : table)
        if (n.code == code) return n.name;
    return nullptr;
}

template <size_t N> Spot find(const Entry (&table)[N], int code) {
    for (const Entry &e : table)
        if (e.code == code) return e.spot;
    return NO_SPOT;
}
} // namespace

Spot spotForCharacter(char c) {
    static const char *const typed[NK_SPOTS] = {
        "qQ1!`~\t", "wW2@", "eE3#", "rR4$", "tT5%", "yY6^", "uU7&", "iI8*", "oO9(", "pP0)-_=+[{]}\\|", "\b",
        "aA", "sS", "dD", "fF", "gG", "hH", "jJ", "kK", "lL;:'\"", "\n",
        "", "zZ", "xX", "cC", "vV", "bB", "nN", "mM", ",<", ".>/?", "",
        "", " ", "",
    };
    for (int i = 0; c && i < NK_SPOTS; i++)
        if (std::strchr(typed[i], c)) return Spot(i);
    return NO_SPOT;
}

extern "C" int nk_spot_for_mac(int keycode, int keyboard) {
    // The keys left of 1 and left of Z swap their codes on European keyboards.
    if (keycode == 0x32) return keyboard == NK_ISO ? AT_Z : AT_Q;
    if (keycode == 0x0A) return keyboard == NK_ISO ? AT_Q : AT_Z;
    if (keycode == 0x2A && keyboard != NK_ANSI) return AT_L; // beside enter in the middle row there
    if (keycode == 0x66) return keyboard == NK_JIS ? AT_PAW : AT_PAW_R; // eisu, or hanja on Korean keyboards
    return find(kMac, keycode);
}
extern "C" int nk_spot_for_windows(int scancode, int e0) { return e0 ? find(kWindowsE0, scancode) : find(kWindows, scancode); }

extern "C" const char *nk_key_name_for_mac(int keycode, int keyboard) {
    if (keycode == 0x66) return keyboard == NK_JIS ? "英数" : "한자";
    if (keycode == 0x68) return keyboard == NK_JIS ? "かな" : "한/영";
    return nameOf(kMacNames, keycode);
}
extern "C" const char *nk_key_name_for_windows(int scancode, int e0) { return nameOf(kWindowsNames, scancode | (e0 ? 0x100 : 0)); }
