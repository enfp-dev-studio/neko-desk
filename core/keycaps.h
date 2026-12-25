// Keycaps that float up with what was just typed and fade away. Movement and timing are KuroCat's.
#pragma once
#include "shapes.h"

#include <random>

struct Keycap {
    char shows[16]; // UTF-8; gone together with the keycap
    Pt at, velocity;
    float turn, age;
};

struct Keycaps {
    static constexpr float kLife = 1.25f;
    std::vector<Keycap> all;
    double last = -10;
    int cascade = 0; // quick presses fan out, so that they stay readable

    void pop(const char *shows, Pt from, float unit, double now, std::minstd_rand &rng); // `unit`: scene units to a point on screen
    void step(float dt);
};

// How large and how solid one is at its age.
float sizeOf(const Keycap &);
float alphaOf(const Keycap &);
float widthOf(const Keycap &); // in points; every keycap is kKeycapHeight tall
constexpr float kKeycapHeight = 25;

/// A box with round corners around the origin, turned and moved.
std::vector<Pt> roundedBox(float w, float h, float r, float turn, Pt at);
