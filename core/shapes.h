// Soft shapes: limbs and bodies as distances on a coarse grid, turned into outlines the apps can fill and stroke.
#pragma once
#include "neko.h"

#include <vector>

using Pt = NkPoint;
inline Pt operator+(Pt a, Pt b) { return {a.x + b.x, a.y + b.y}; }
inline Pt operator-(Pt a, Pt b) { return {a.x - b.x, a.y - b.y}; }
inline Pt operator*(Pt a, float k) { return {a.x * k, a.y * k}; }

struct Knot { Pt at; float r; }; // a point on a centre line and how thick the limb is there

/// Distance to a shape on its own patch of a grid shared by everything: below zero inside, right up to kMargin outside.
struct Field {
    static constexpr float kStep = 5, kMargin = 16, kFar = 99; // scene px
    int x0 = 0, y0 = 0, w = 0, h = 0;                          // the patch, in grid steps
    std::vector<float> d;

    Field() = default;
    explicit Field(const std::vector<Knot> &tube);  // a smooth tube through the knots
    float at(Pt p) const;
    void blend(const Field &other, float softness); // melts another shape into this one
    void within(const Field &other, float inset);   // keeps only what is that far inside the other
    /// Closed outlines where the distance is `level`, in scene px.
    std::vector<std::vector<Pt>> outline(float level) const;
};

/// A smooth curve through all the points, `n` pieces between each two.
std::vector<Pt> spline(const std::vector<Pt> &through, int n);
