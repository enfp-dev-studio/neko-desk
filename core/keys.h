// The cats' own small keyboard, and where the keys of a real one land on it.
#pragma once
#include "neko.h"

enum Spot : signed char {
    AT_Q, AT_W, AT_E, AT_R, AT_T, AT_Y, AT_U, AT_I, AT_O, AT_P, AT_BACK,
    AT_A, AT_S, AT_D, AT_F, AT_G, AT_H, AT_J, AT_K, AT_L, AT_ENTER,
    AT_SHIFT, AT_Z, AT_X, AT_C, AT_V, AT_B, AT_N, AT_M, AT_COMMA, AT_DOT, AT_SHIFT_R,
    AT_PAW, AT_SPACE, AT_PAW_R,
    NO_SPOT = NK_SPOT_NONE
};

// In key widths from the top left corner.
struct Place { float column, row, width; };
constexpr float kColumns = 11.25f;
extern const Place kPlaces[NK_SPOTS];

Spot spotForCharacter(char c); // where it is typed on a US keyboard; '\n' is enter, '\b' is backspace
