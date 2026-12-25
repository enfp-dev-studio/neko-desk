// Where the keys of a real keyboard are, from left to right, and which of the cats' few keys that is.
#pragma once
#include "neko.h"

// The real keyboard, squeezed to its letters. Used only on the way from a key code to one of the cats' keys.
enum Spot : signed char {
    AT_Q, AT_W, AT_E, AT_R, AT_T, AT_Y, AT_U, AT_I, AT_O, AT_P, AT_BACK,
    AT_A, AT_S, AT_D, AT_F, AT_G, AT_H, AT_J, AT_K, AT_L, AT_ENTER,
    AT_SHIFT, AT_Z, AT_X, AT_C, AT_V, AT_B, AT_N, AT_M, AT_COMMA, AT_DOT, AT_SHIFT_R,
    AT_PAW, AT_SPACE, AT_PAW_R,
    SPOTS, NO_SPOT = -1
};

extern const float kColumn[SPOTS]; // of the middle of each, in key widths; the whole keyboard is 11.25 wide
int catsKeyAt(float column);       // 0 is the leftmost

Spot spotForMac(int keycode, int keyboard);
Spot spotForWindows(int scancode, int e0);
Spot spotForCharacter(char c); // where it is typed on a US keyboard; '\n' is enter, '\b' is backspace
