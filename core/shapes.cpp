#include "shapes.h"

#include <algorithm>
#include <cmath>

Field::Field(const std::vector<Knot> &tube) {
    Pt low = tube[0].at, high = low;
    for (const Knot &k : tube) {
        float reach = k.r + kMargin;
        low = {std::min(low.x, k.at.x - reach), std::min(low.y, k.at.y - reach)};
        high = {std::max(high.x, k.at.x + reach), std::max(high.y, k.at.y + reach)};
    }
    x0 = int(std::floor(low.x / kStep));
    y0 = int(std::floor(low.y / kStep));
    w = int(std::ceil(high.x / kStep)) - x0 + 1;
    h = int(std::ceil(high.y / kStep)) - y0 + 1;
    d.assign(size_t(w) * size_t(h), kFar);
    for (size_t k = 0; k + 1 < tube.size(); k++) {
        Knot a = tube[k], b = tube[k + 1];
        Pt along = b.at - a.at;
        float length2 = along.x * along.x + along.y * along.y, thinner = a.r - b.r, side2 = length2 - thinner * thinner, limit = 1;
        if (side2 <= 1e-3f) { // one end swallows the other: a ball
            if (b.r > a.r) a = b;
            b = a;
            along = {1, 0};
            length2 = side2 = 1;
            thinner = limit = 0;
        }
        float length = std::sqrt(length2), slope = thinner / std::sqrt(side2), reach = std::max(a.r, b.r) + kMargin;
        Pt u = along * (1 / length);
        int i0 = std::max(0, int((std::min(a.at.x, b.at.x) - reach) / kStep - float(x0)));
        int i1 = std::min(w - 1, int((std::max(a.at.x, b.at.x) + reach) / kStep - float(x0)) + 1);
        int j0 = std::max(0, int((std::min(a.at.y, b.at.y) - reach) / kStep - float(y0)));
        int j1 = std::min(h - 1, int((std::max(a.at.y, b.at.y) + reach) / kStep - float(y0)) + 1);
        for (int j = j0; j <= j1; j++) {
            float *row = &d[size_t(j) * size_t(w)], py = float(y0 + j) * kStep - a.at.y;
            for (int i = i0; i <= i1; i++) {
                float px = float(x0 + i) * kStep - a.at.x;
                float forward = px * u.x + py * u.y, out = std::fabs(px * u.y - py * u.x);
                float t = std::min(std::max((forward - out * slope) / length, 0.f), limit);
                float rest = forward - t * length;
                row[i] = std::min(row[i], std::sqrt(out * out + rest * rest) - (a.r - thinner * t));
            }
        }
    }
}

float Field::at(Pt p) const {
    float x = p.x / kStep - float(x0), y = p.y / kStep - float(y0);
    if (x < 0 || y < 0 || x >= float(w - 1) || y >= float(h - 1)) return kFar;
    int i = int(x), j = int(y);
    const float *a = &d[size_t(j) * size_t(w) + size_t(i)], *b = a + w;
    x -= float(i);
    y -= float(j);
    return (a[0] * (1 - x) + a[1] * x) * (1 - y) + (b[0] * (1 - x) + b[1] * x) * y;
}

void Field::blend(const Field &other, float softness) {
    int l = std::min(x0, other.x0), t = std::min(y0, other.y0), r = std::max(x0 + w, other.x0 + other.w), b = std::max(y0 + h, other.y0 + other.h);
    if (l != x0 || t != y0 || r != x0 + w || b != y0 + h) { // room for both
        std::vector<float> larger(size_t(r - l) * size_t(b - t), kFar);
        for (int j = 0; j < h; j++)
            std::copy_n(&d[size_t(j) * size_t(w)], w, &larger[size_t(j + y0 - t) * size_t(r - l) + size_t(x0 - l)]);
        d.swap(larger);
        x0 = l;
        y0 = t;
        w = r - l;
        h = b - t;
    }
    for (int j = 0; j < other.h; j++) {
        float *row = &d[size_t(j + other.y0 - y0) * size_t(w) + size_t(other.x0 - x0)];
        const float *add = &other.d[size_t(j) * size_t(other.w)];
        for (int i = 0; i < other.w; i++) {
            float near = std::max(softness - std::fabs(row[i] - add[i]), 0.f);
            row[i] = std::min(row[i], add[i]) - near * near * 0.25f / softness;
        }
    }
}

void Field::within(const Field &other, float inset) {
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            int x = i + x0 - other.x0, y = j + y0 - other.y0;
            bool there = x >= 0 && y >= 0 && x < other.w && y < other.h;
            float &here = d[size_t(j) * size_t(w) + size_t(i)];
            here = std::max(here, there ? other.d[size_t(y) * size_t(other.w) + size_t(x)] + inset : kFar);
        }
}

std::vector<std::vector<Pt>> Field::outline(float level) const {
    // Walks the cells the line passes through. Every crossing sits on a grid edge: 2 * index for the edge to the right of a
    // grid point, 2 * index + 1 for the edge below it.
    std::vector<std::vector<Pt>> loops;
    std::vector<int> next(d.size() * 2, -1);
    std::vector<int> starts;
    auto link = [&](int from, int to) {
        next[size_t(from)] = to;
        starts.push_back(from);
    };
    for (int j = 0; j + 1 < h; j++)
        for (int i = 0; i + 1 < w; i++) {
            int p = j * w + i;
            float a = d[size_t(p)] - level, b = d[size_t(p + 1)] - level, c = d[size_t(p + w + 1)] - level, e = d[size_t(p + w)] - level;
            int inside = (a < 0) | (b < 0) << 1 | (c < 0) << 2 | (e < 0) << 3;
            if (inside == 0 || inside == 15) continue;
            int top = 2 * p, right = 2 * (p + 1) + 1, bottom = 2 * (p + w), left = 2 * p + 1;
            switch (inside) { // the inside stays on the right-hand side
            case 1: link(top, left); break;
            case 2: link(right, top); break;
            case 3: link(right, left); break;
            case 4: link(bottom, right); break;
            case 5: link(top, right); link(bottom, left); break;
            case 6: link(bottom, top); break;
            case 7: link(bottom, left); break;
            case 8: link(left, bottom); break;
            case 9: link(top, bottom); break;
            case 10: link(right, bottom); link(left, top); break;
            case 11: link(right, bottom); break;
            case 12: link(left, right); break;
            case 13: link(top, right); break;
            case 14: link(left, top); break;
            }
        }
    for (int start : starts) {
        if (next[size_t(start)] < 0) continue;
        std::vector<Pt> loop;
        for (int e = start; e >= 0 && next[size_t(e)] >= 0;) {
            int p = e / 2, q = e & 1 ? p + w : p + 1;
            float a = d[size_t(p)] - level, b = d[size_t(q)] - level, t = a / (a - b) * kStep;
            Pt at{float(x0 + p % w) * kStep, float(y0 + p / w) * kStep};
            loop.push_back(e & 1 ? Pt{at.x, at.y + t} : Pt{at.x + t, at.y});
            int to = next[size_t(e)];
            next[size_t(e)] = -1;
            e = to;
        }
        loops.push_back(std::move(loop));
    }
    return loops;
}

std::vector<Pt> spline(const std::vector<Pt> &p, int n) {
    std::vector<Pt> line;
    size_t last = p.size() - 1;
    for (size_t i = 0; i < last; i++) {
        Pt b = p[i], c = p[i + 1], a = i ? p[i - 1] : b * 2 - c, e = i + 1 < last ? p[i + 2] : c * 2 - b;
        for (int k = 0; k < n; k++) {
            float t = float(k) / float(n);
            line.push_back((b * 2 + (c - a) * t + (a * 2 - b * 5 + c * 4 - e) * (t * t) + (b * 3 - a - c * 3 + e) * (t * t * t)) * 0.5f);
        }
    }
    line.push_back(p[last]);
    return line;
}
