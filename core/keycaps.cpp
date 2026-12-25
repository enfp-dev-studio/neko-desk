#include "keycaps.h"

#include <algorithm>
#include <cmath>
#include <cstring>

void Keycaps::pop(const char *shows, Pt from, float unit, double now, std::minstd_rand &rng) {
    Keycap k{};
    if (std::strlen(shows) >= sizeof k.shows) return;
    std::strcpy(k.shows, shows);
    auto random = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
    constexpr float spread[] = {-10, 14, -22, 26, 2, 36};
    cascade = now - last < 0.38 ? (cascade + 1) % 6 : 0;
    last = now;
    float dx = spread[cascade] + random(-3, 3);
    k.at = from + Pt{dx * 0.45f, -26.f - float(cascade % 2) * 8} * unit;
    k.velocity = Pt{dx * 0.65f, -36 - random(0, 14)} * unit;
    k.turn = random(-0.07f, 0.07f);
    all.push_back(k);
    if (all.size() > 16) all.erase(all.begin());
}

void Keycaps::step(float dt) {
    for (Keycap &k : all) {
        k.age += dt;
        k.at = k.at + k.velocity * dt;
        k.velocity.x *= 1 - dt * 2.4f;
        k.velocity.y *= 1 - dt * 1.6f;
    }
    all.erase(std::remove_if(all.begin(), all.end(), [](const Keycap &k) { return k.age >= kLife; }), all.end());
}

float sizeOf(const Keycap &k) {
    if (k.age < 0.09f) return 0.72f + 0.38f * std::sin(k.age / 0.09f * 3.14159265f * 0.65f);
    if (k.age < 0.18f) return 1.10f - 0.10f * (k.age - 0.09f) / 0.09f;
    return 1;
}
float alphaOf(const Keycap &k) { return std::min(1.f, std::max(0.f, 1 - (k.age / Keycaps::kLife - 0.62f) / 0.38f)); }
float widthOf(const Keycap &k) {
    auto letters = std::count_if(k.shows, k.shows + std::strlen(k.shows), [](char c) { return (c & 0xC0) != 0x80; });
    return letters <= 1 ? 26.f : letters == 2 ? 33.f : 41.f;
}

std::vector<Pt> roundedBox(float w, float h, float r, float turn, Pt at) {
    constexpr int kSteps = 6;
    std::vector<Pt> p;
    float c = std::cos(turn), s = std::sin(turn);
    for (int corner = 0; corner < 4; corner++)
        for (int i = 0; i <= kSteps; i++) {
            float a = (float(corner) + float(i) / kSteps) * 1.57079633f;
            float x = (corner == 0 || corner == 3 ? 1 : -1) * (w / 2 - r) + r * std::cos(a);
            float y = (corner < 2 ? 1 : -1) * (h / 2 - r) + r * std::sin(a);
            p.push_back({at.x + x * c - y * s, at.y + x * s + y * c});
        }
    return p;
}
