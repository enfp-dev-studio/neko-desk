#include "neko.h"
#include "keycaps.h"
#include "keys.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <deque>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace {

struct Vec { float x, y; };

enum Pose { DESK, YAWN, GROOM, GROOM2, GROOM3, STRETCH, LOAF, SLEEP, SCARED, STARTLE_AIR, POSES };
constexpr const char *kPoseFile[POSES] = {"desk/body", "yawn", "groom", "groom2", "groom3", "stretch", "loaf", "sleep",
                                          "scared", "startle_air"};
struct PoseFit { float dx, dy, scale; bool flip, skip; };
struct Press { float downS[2], holdS[2], spring[2], damping, depth, squash, dip; }; // pairs: unhurried, fast
struct CatMotion { float scale; Vec anchor; float rest, breath[2]; Vec shadow; Press press; PoseFit poses[POSES - 1]; };

#include "motion_data.h"

constexpr const char *kBreed[NK_BREEDS] = {"cheese", "russian", "ragdoll"};
constexpr float kPi = 3.14159265f;
constexpr float kPadPx = 16; // clear margin under every full-body picture

// ── Pictures ──
enum Part { EYES_OPEN = POSES, EYES_CLOSED, EYES_HAPPY, KEYCAP, SHADOW, PER_CAT };
enum { TRAY_BACK = PER_CAT * NK_BREEDS, TRAY_FRONT = TRAY_BACK + NK_BREEDS, HEART = TRAY_FRONT + NK_BREEDS, SPARKLE, IMAGES };

const std::array<std::string, IMAGES> &imagePaths() {
    static const std::array<std::string, IMAGES> paths = [] {
        std::array<std::string, IMAGES> p;
        const char *eyes[] = {"open", "closed", "happy"};
        for (int b = 0; b < NK_BREEDS; b++) {
            std::string dir = std::string("cats/") + kBreed[b] + "/";
            for (int i = 0; i < POSES; i++) p[b * PER_CAT + i] = dir + kPoseFile[i] + ".png";
            for (int i = 0; i < 3; i++) p[b * PER_CAT + EYES_OPEN + i] = dir + "desk/eyes_" + eyes[i] + ".png";
            p[b * PER_CAT + KEYCAP] = std::string("keyboard/cap_") + kBreed[b] + ".png";
            p[b * PER_CAT + SHADOW] = dir + "desk/shadow.png";
            p[TRAY_BACK + b] = "keyboard/tray_back_" + std::to_string(b + 1) + ".png";
            p[TRAY_FRONT + b] = "keyboard/tray_front_" + std::to_string(b + 1) + ".png";
        }
        p[HEART] = "fx/heart.png";
        p[SPARKLE] = "fx/sparkle.png";
        return p;
    }();
    return paths;
}

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> mask; // one byte per 4x4 px block
    static constexpr int kCell = 4;
    int columns() const { return (w + kCell - 1) / kCell; }
};

// ── Small maths ──
struct Mat {
    float a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;
    static Mat move(float x, float y) { return {1, 0, 0, 1, x, y}; }
    static Mat scale(float x, float y) { return {x, 0, 0, y, 0, 0}; }
    Mat operator*(const Mat &m) const { // apply m first
        return {a * m.a + c * m.b, b * m.a + d * m.b, a * m.c + c * m.d, b * m.c + d * m.d,
                a * m.tx + c * m.ty + tx, b * m.tx + d * m.ty + ty};
    }
};
float clamp01(float v) { return std::min(1.f, std::max(0.f, v)); }
float smooth(float p) { p = clamp01(p); return p * p * (3 - 2 * p); }
float easeOut(float p) { p = 1 - clamp01(p); return 1 - p * p; }
float mix(float a, float b, float k) { return a + (b - a) * k; }

// ── Body movement: the same shapes the phone app uses ──
enum Move { REST, SQUASH, STRETCH_UP, BREATHE, SHAKE, HOP, MELT };
struct Body { float y = 0, sx = 1, sy = 1, dx = 0; };

Body bodyAt(Move move, float t, float dur, float amp) {
    Body m;
    float p = clamp01(t / dur), e = std::sin(kPi * p);
    switch (move) {
    case REST: break;
    case SQUASH: m.sy = 1 - amp * e; m.sx = 1 + amp * 0.6f * e; break;
    case STRETCH_UP: m.sy = 1 + amp * e; m.sx = 1 - amp * 0.5f * e; break;
    case BREATHE: {
        float b = 0.5f - 0.5f * std::cos(2 * kPi * t / 2.6f);
        m.sy = 1 + amp * b; m.sx = 1 - amp * 0.4f * b; break;
    }
    case SHAKE: m.dx = std::sin(2 * kPi * 8 * p) * amp * (1 - p * 0.5f); break;
    case HOP: m.y = e * amp; m.sy = 1 - std::sin(2 * kPi * p) * 0.1f; m.sx = 1 / std::sqrt(m.sy); break;
    case MELT: { // sinks into the next pose
        float k = 1 - smooth(p); m.sy = 1 + amp * k; m.sx = 1 - amp * 0.6f * k; break;
    }
    }
    return m;
}

struct Step { Pose pose; float dur; Move move; float amp; };
constexpr float kForever = 1e9f;

// One knead: the whole cat pushes its keycap down and both come back up together.
struct Knead {
    double at = -10;
    float dn = 0.05f, hold = 0, spring = 30; // chosen by how soon it follows the last one
    float depth0 = 0, squash0 = 0;           // where the last one had got to
    bool rapid = false;                      // pressed again at once: stays most of the way down
    double shutAt = -10;                     // eyes
    bool shut = false;
};

struct Cat {
    bool on = true;
    float x = 0;
    std::vector<Step> steps; // empty = sitting at the keyboard
    double stepAt = 0;
    double wakeAt = 0;       // > 0 while waiting to be woken
    bool startled = false;
    bool asleep = false;     // from the moment it heads for sleep
    bool waking = false;     // on its way back to the keyboard
    Knead knead;
    double nextBlink = 1, blinkAt = -10;
    double happyUntil = -10, petAt = -10, purrUntil = -10;
    float rub = 0;
};

// Who does what. Two cats share the keys, split down the middle, and one looks after the mouse.
enum Role { LEFT_KEYS, RIGHT_KEYS, MOUSE, ROLES };
constexpr float kMiddle = 5.6f; // in key widths

struct Mouse {
    float x = 0.5f, y = 0.5f;
    bool down[2] = {};
    bool dragging = false; // moved with the left button down
    float wheel = 0;       // turned since the last tick
};

struct Particle { int image; float x, y, size; double at; };

constexpr double kBlink = 0.13;
constexpr double kRestAfter = 20;                                 // small habits begin
constexpr double kSleepAfter[NK_BREEDS] = {240, 360, 120};
constexpr float kFxPx = 78, kFxRise = 120;
constexpr double kFxLife = 1.5;

} // namespace

struct NekoCore {
    std::minstd_rand rng;
    std::array<Image, IMAGES> images;
    std::array<Cat, NK_BREEDS> cats;
    std::vector<Particle> fx;
    std::vector<NkSprite> sprites;
    std::vector<int> owner; // per sprite: breed, keyboard or none
    std::vector<NkPoint> points; // of every curve among the sprites
    std::vector<int> ends;
    std::deque<int> sounds;
    std::deque<double> recent; // presses in the last five seconds
    double now = 0, idle = 0, speed = 1, nextHabit = 0;
    double lastDown = -10, streakFrom = 0, nextSparkle = 0;
    struct Pressed { int spot; char shows[16]; };
    std::vector<Pressed> pressed;     // since the last tick
    Keycaps keycaps;
    bool letters = true;              // float up what is typed
    std::array<int, NK_SPOTS> held{}; // real keys that are down on each spot
    Mouse mouse;
    std::array<double, 2> rested{};   // since the keys and since the mouse were last used
    std::array<int, ROLES> cast = {NK_RUSSIAN, NK_RAGDOLL, NK_CHEESE}; // swap two of these and the cats trade places
    bool started = false, excited = false, isPrivate = false;
    float hoverX = 0, hoverY = 0;
    int hoverCat = NK_HIT_NONE;
    int day = 0;
    int64_t count = 0;

    explicit NekoCore(uint32_t seed) : rng(seed) { seat(); }

    float random(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); }

    void seat() {
        int n = 0, i = 0;
        for (auto &c : cats) n += c.on;
        for (auto &c : cats)
            if (c.on) c.x = motion::seatX + (i++ - (n - 1) / 2.f) * motion::seatGap;
    }

    // ── Steps ──
    void play(int b, std::vector<Step> steps) {
        cats[b].steps = std::move(steps);
        cats[b].stepAt = now;
    }
    void sitDown(int b) {
        cats[b].steps.clear();
        cats[b].asleep = cats[b].waking = false;
        cats[b].wakeAt = 0;
    }

    void advance(int b) {
        Cat &c = cats[b];
        while (!c.steps.empty() && now - c.stepAt >= c.steps[0].dur) {
            c.stepAt += c.steps[0].dur;
            c.steps.erase(c.steps.begin());
            if (c.steps.empty()) sitDown(b);
        }
    }

    void goToSleep(int b) {
        cats[b].asleep = true;
        cats[b].purrUntil = now + 25;
        std::vector<Step> steps = {{YAWN, 1.5f, STRETCH_UP, 0.05f}};
        if (!fit(b, LOAF).skip) steps.insert(steps.end(), {{LOAF, 0.4f, MELT, 0.1f}, {LOAF, 2.2f, BREATHE, 0.03f}});
        steps.insert(steps.end(), {{SLEEP, 0.45f, MELT, 0.1f}, {SLEEP, kForever, BREATHE, 0.03f}});
        play(b, std::move(steps));
    }

    void wake(int b) {
        Cat &c = cats[b];
        c.wakeAt = 0;
        c.asleep = false;
        c.waking = true;
        c.purrUntil = now;
        if (c.startled) play(b, {{STARTLE_AIR, 0.42f, HOP, 70}});
        else play(b, {{fit(b, LOAF).skip ? SLEEP : LOAF, 0.2f, STRETCH_UP, 0.12f}});
    }

    void habit(int b) {
        float dice = random(0, 1);
        if (dice < 0.45f) play(b, {{GROOM, 4.f, REST, 0}});
        else if (dice < 0.7f && !fit(b, STRETCH).skip) play(b, {{STRETCH, 1.7f, STRETCH_UP, 0.06f}});
        else play(b, {{YAWN, 1.7f, STRETCH_UP, 0.05f}});
    }

    static const PoseFit &fit(int b, Pose pose) { return motion::cats[b].poses[pose - 1]; }

    // ── Kneading ── (how one cat presses: kneadPress, kneadAt, eyesShut, drawSitting)
    static float outPow(float p) { return 1 - std::pow(1 - clamp01(p), 2.2f); }
    static float springBack(float u, float w, float z) { return std::exp(-z * w * u) * (std::cos(w * u) + z * std::sin(w * u)); }

    // How deep the keycap is and how flat the cat, both 0..1. Springs a little past 0 on the way back.
    void kneadAt(int b, float &depth, float &squash) const {
        const Knead &k = cats[b].knead;
        float z = motion::cats[b].press.damping, t = float(now - k.at);
        float end = 1 - smooth((t - 0.29f) / 0.11f); // still again within 0.4 s
        if (end <= 0) { depth = squash = 0; return; }
        if (k.rapid && t >= k.dn) {
            // Only a little way up while the presses keep coming, then the rest.
            constexpr float wait = motion::rapidWaitS, rise = motion::rapidRise;
            float v = t < wait ? 1 - rise * smooth((t - k.dn) / (wait - k.dn)) : (1 - rise) * springBack(t - wait, k.spring, z);
            depth = squash = v * end;
            return;
        }
        float bottom = k.dn + k.hold, lag = bottom + 0.022f; // the body sinks a little longer than the key
        depth = t < bottom ? mix(k.depth0, 1, outPow(t / k.dn)) : springBack(t - bottom, k.spring, z);
        squash = t < lag ? mix(k.squash0, 1, 0.68f * outPow(t / (k.dn * 1.1f)) + 0.32f * smooth(t / lag))
                         : springBack(t - lag, k.spring, z * 0.85f);
        depth *= end;
        squash *= end;
    }
    bool kneading(int b) const { return now - cats[b].knead.at < 0.45; }

    void kneadPress(int b) {
        Cat &c = cats[b];
        Knead &k = c.knead;
        const Press &m = motion::cats[b].press;
        float gap = float(now - k.at), hurry = clamp01((0.3f - gap) / 0.2f);
        kneadAt(b, k.depth0, k.squash0);
        k.rapid = gap < motion::rapidWithinS;
        k.dn = mix(m.downS[0], m.downS[1], hurry);
        k.hold = mix(m.holdS[0], m.holdS[1], hurry);
        k.spring = mix(m.spring[0], m.spring[1], hurry);
        k.at = now - 1 / 60.; // on its way in the very frame the press comes in with
        if (!k.shut && gap >= motion::shutGapS) { // squeezes its eyes; keeps them open through steady typing
            k.shut = true;
            k.shutAt = now - c.blinkAt < kBlink ? c.blinkAt : now;
        }
    }
    void openEyes(int b) {
        Knead &k = cats[b].knead;
        float depth, squash;
        kneadAt(b, depth, squash);
        if (k.shut && (now - k.shutAt >= motion::maxShutS || (now - k.at > k.dn && depth < 0.5f))) {
            k.shut = false;
        }
    }

    // The cat for one side of the keyboard. One alone takes both sides; the one with the mouse steps in only when neither is here.
    int catFor(Role side) const {
        for (int b : {cast[side], cast[side == LEFT_KEYS ? RIGHT_KEYS : LEFT_KEYS], cast[MOUSE]})
            if (cats[size_t(b)].on) return b;
        return -1;
    }
    int catFor(int spot) const {
        const Place &at = kPlaces[spot];
        bool onLeft = at.column + at.width / 2 < kMiddle;
        int mine = catFor(onLeft ? LEFT_KEYS : RIGHT_KEYS), other = catFor(onLeft ? RIGHT_KEYS : LEFT_KEYS);
        bool ready = cats[size_t(mine)].steps.empty(), otherReady = cats[size_t(other)].steps.empty();
        if (spot == AT_SPACE && ready && otherReady) // whoever rested longer
            return cats[size_t(other)].knead.at < cats[size_t(mine)].knead.at ? other : mine;
        return ready ? mine : otherReady ? other : -1; // the other one helps out while this one wakes up
    }
    void press(const Pressed &p) {
        int who = catFor(p.spot);
        if (letters && *p.shows) {
            Pt over{cats[size_t(who >= 0 ? who : catFor(LEFT_KEYS))].x, motion::capY};
            keycaps.pop(p.shows, over, 1 / motion::ptPerPx, now, rng);
        }
        if (who >= 0) return kneadPress(who);
        for (int b = 0; b < NK_BREEDS; b++) // everyone is still waking up: a key gives way under one of them
            if (cats[b].on && cats[b].waking && cats[b].startled) kneadPress(b);
    }

    void key(int spot, bool down, const char *shows) {
        if (isPrivate || spot < 0 || spot >= NK_SPOTS) return;
        held[size_t(spot)] = std::max(0, held[size_t(spot)] + (down ? 1 : -1));
        if (!down) return;
        Pressed p{spot, {}};
        if (shows) std::snprintf(p.shows, sizeof p.shows, "%s", shows);
        pressed.push_back(p);
    }
    void releaseKeys() { held.fill(0); }

    void moveMouse(float x, float y) {
        x = clamp01(x);
        y = clamp01(y);
        if (x == mouse.x && y == mouse.y) return;
        mouse.x = x;
        mouse.y = y;
        mouse.dragging = mouse.down[NK_LEFT];
        rested[NK_MOUSE] = 0;
    }
    void mouseButton(int button, bool down) {
        if (button != NK_LEFT && button != NK_RIGHT) return;
        mouse.down[button] = down;
        if (button == NK_LEFT) mouse.dragging = false;
        rested[NK_MOUSE] = 0;
    }
    void mouseWheel(float notches) {
        mouse.wheel += notches;
        rested[NK_MOUSE] = 0;
    }
    void setPrivate(bool on) {
        if (on == isPrivate) return;
        isPrivate = on;
        pressed.clear();
        keycaps.all.clear();
        releaseKeys();
        for (int b = 0; b < NK_BREEDS; b++)
            if (on && !cats[b].asleep) sitDown(b);
    }

    void typed() {
        count += int64_t(pressed.size());
        idle = rested[NK_KEYS] = 0;
        nextHabit = kRestAfter;
        if (now - lastDown > 1) { streakFrom = now; recent.clear(); }
        lastDown = now;

        std::vector<int> sleepers;
        for (int b = 0; b < NK_BREEDS; b++)
            if (cats[b].on && cats[b].asleep && cats[b].wakeAt == 0) sleepers.push_back(b);
        std::shuffle(sleepers.begin(), sleepers.end(), rng);
        for (size_t i = 0; i < sleepers.size(); i++) { // one after another, the first with a start
            cats[sleepers[i]].startled = i == 0;
            cats[sleepers[i]].wakeAt = now + 0.08 * double(i);
        }
        for (int b = 0; b < NK_BREEDS; b++)
            if (cats[b].on && !cats[b].asleep && !cats[b].waking && !cats[b].steps.empty()) sitDown(b); // drop the habit and knead

        for (const Pressed &p : pressed) {
            recent.push_back(now);
            press(p);
        }
        pressed.clear();
    }

    // ── Petting and effects ──
    void sparkle(int image, int b, float from, float to) {
        float top = motion::seatY - 330 * motion::cats[b].scale;
        for (size_t i = sprites.size(); i-- > 0;)
            if (owner[i] == b) { top = std::min(top + 400, boxTop(sprites[i])); break; }
        fx.push_back({image, cats[b].x + random(from, to), top + 20, kFxPx * random(0.85f, 1.1f), now});
    }
    float boxTop(const NkSprite &s) const {
        const Image &im = images[size_t(s.image)];
        return std::min({s.ty, s.b * im.w + s.ty, s.d * im.h + s.ty, s.b * im.w + s.d * im.h + s.ty});
    }
    void pet(int b) {
        Cat &c = cats[b];
        if (!c.on) return;
        c.petAt = now;
        c.happyUntil = now + 1.8;
        sparkle(HEART, b, -90, -30);
        sparkle(HEART, b, 30, 90);
        if (c.asleep) {
            c.purrUntil = now + 12;
            return;
        }
        sounds.push_back(b * 2 + (random(0, 1) < 0.5f));
        if (!c.steps.empty()) sitDown(b);
        idle = 0;
        nextHabit = kRestAfter;
    }
    void hover(float x, float y) {
        int hit = nk_hit(this, x, y);
        if (hit >= 0 && hit == hoverCat) {
            Cat &c = cats[size_t(hit)];
            c.rub += std::hypot(x - hoverX, y - hoverY);
            if (c.rub > 260 && now - c.petAt > 0.7) {
                c.rub = 0;
                pet(hit);
            }
        }
        hoverCat = hit;
        hoverX = x;
        hoverY = y;
    }

    // ── Time ──
    void rollDay() {
        std::time_t t = std::time(nullptr);
        std::tm l{};
#ifdef _WIN32
        localtime_s(&l, &t);
#else
        localtime_r(&t, &l);
#endif
        setDay((l.tm_year + 1900) * 10000 + (l.tm_mon + 1) * 100 + l.tm_mday);
    }
    void setDay(int d) {
        if (d != day) { day = d; count = 0; }
    }

    int tick(double t) {
        double dt = started ? std::max(0.0, t - now) : 0;
        started = true;
        if (int64_t(t) != int64_t(now) || !day) rollDay();
        now = t;
        idle += dt * speed;
        for (double &r : rested) r += dt * speed;
        for (auto &c : cats) c.rub = std::max(0.f, c.rub - float(dt) * 120);

        if (!pressed.empty()) typed();
        for (int keys : held)
            if (keys) idle = rested[NK_KEYS] = 0; // holding a key: someone is there
        if (mouse.down[NK_LEFT] || mouse.down[NK_RIGHT]) rested[NK_MOUSE] = 0;

        for (int b = 0; b < NK_BREEDS; b++) {
            Cat &c = cats[b];
            if (!c.on) continue;
            if (c.wakeAt > 0 && now >= c.wakeAt) wake(b);
            advance(b);
            if (now >= c.nextBlink) {
                if (!kneading(b)) c.blinkAt = now;
                c.nextBlink = now + random(2.5f, 6);
            }
            openEyes(b);
            if (!c.asleep && c.steps.empty() && idle >= kSleepAfter[b]) goToSleep(b);
        }
        if (!isPrivate && idle >= kRestAfter && idle >= nextHabit) {
            nextHabit = idle + random(5, 11);
            std::vector<int> free;
            for (int b = 0; b < NK_BREEDS; b++)
                if (cats[b].on && cats[b].steps.empty()) free.push_back(b);
            if (!free.empty()) habit(free[size_t(random(0, float(free.size()) - 0.01f))]);
        }

        while (!recent.empty() && now - recent.front() > 5) recent.pop_front();
        bool fast = now - lastDown < 1 && now - streakFrom > 5 && recent.size() >= 20;
        if (fast && (!excited || now >= nextSparkle)) {
            for (int b = 0; b < NK_BREEDS; b++)
                if (cats[b].on && !cats[b].asleep) sparkle(SPARKLE, b, -130, -30), sparkle(SPARKLE, b, 30, 130);
            nextSparkle = now + 4;
        }
        excited = fast;
        keycaps.step(std::min(float(dt), 1 / 25.f));
        fx.erase(std::remove_if(fx.begin(), fx.end(), [&](const Particle &p) { return now - p.at > kFxLife; }), fx.end());

        draw();
        mouse.wheel = 0;
        return liveliness();
    }

    int liveliness() const {
        if (!fx.empty() || !keycaps.all.empty()) return NK_LIVELY;
        for (int b = 0; b < NK_BREEDS; b++) {
            const Cat &c = cats[b];
            if (!c.on) continue;
            if (c.wakeAt > 0 || now - c.petAt < 0.6) return NK_LIVELY;
            if (!c.steps.empty() && c.steps[0].move != BREATHE && c.steps[0].move != REST)
                return NK_LIVELY;
            if (kneading(b)) return NK_LIVELY;
        }
        return NK_SLOW;
    }

    // ── Drawing ──
    void add(int image, const Mat &m, float alpha, int who, float rows = 1e9f) {
        rows = std::min(rows, float(images[size_t(image)].h));
        sprites.push_back({image, rows, m.a, m.b, m.c, m.d, m.tx, m.ty, alpha, nullptr, nullptr, 0, 0, 0, nullptr});
        owner.push_back(who);
    }
    void addCurve(int kind, const std::vector<std::vector<Pt>> &paths, uint32_t color, float width, int who, float alpha = 1) {
        size_t from = points.size();
        for (const auto &path : paths) {
            points.insert(points.end(), path.begin(), path.end());
            ends.push_back(int(points.size() - from));
        }
        sprites.push_back({kind, 0, 1, 0, 0, 1, 0, 0, alpha, nullptr, nullptr, int(paths.size()), width, color, nullptr});
        owner.push_back(who);
    }
    void addKeycaps() {
        constexpr float u = 1 / motion::ptPerPx, line = 1.6f, deep = 3.2f; // the rim, and how far it shows below
        for (const Keycap &k : keycaps.all) {
            float s = sizeOf(k) * u, alpha = alphaOf(k), w = widthOf(k), h = kKeycapHeight;
            auto box = [&](float grow, float r, float down) { return roundedBox((w + 2 * grow) * s, (h + 2 * grow) * s, r * s, k.turn, k.at + Pt{0, down * s}); };
            // The rim is a ring, so that nothing dark shows through the face as it fades.
            std::vector<Pt> rim = box(line, 7.5f, 0), low = box(line, 7.5f, deep);
            std::copy(low.begin(), low.begin() + long(rim.size() / 2), rim.begin()); // the two lower corners
            addCurve(NK_FILL, {rim, box(-1.4f, 5.4f, 0)}, 0x080808, 0, NK_HIT_NONE, alpha);
            addCurve(NK_FILL, {box(-1.2f, 5.6f, 0)}, 0xFFFCF6, 0, NK_HIT_NONE, alpha);
            float c = std::cos(k.turn), d = std::sin(k.turn);
            sprites.push_back({NK_TEXT, 0, c, d, -d, c, k.at.x, k.at.y, alpha, nullptr, nullptr, 0, (w > 26 ? 12 : 15.5f) * s, 0x342248, k.shows});
            owner.push_back(NK_HIT_NONE);
        }
    }
    // The lists have stopped growing: now the sprites can point into them.
    void placeCurves() {
        const NkPoint *point = points.data();
        const int *end = ends.data();
        for (NkSprite &s : sprites) {
            if (!s.paths) continue;
            s.points = point;
            s.ends = end;
            point += end[s.paths - 1];
            end += s.paths;
        }
    }

    // A pat makes the cat dip for a moment.
    void pat(const Cat &c, float &sx, float &sy) const {
        float t = float(now - c.petAt);
        if (t >= 0.5f) return;
        Body nudge = bodyAt(SQUASH, t, 0.5f, 0.06f);
        sx *= nudge.sx;
        sy *= nudge.sy;
    }

    void drawSitting(int b, float feet, float squash) {
        const Cat &c = cats[b];
        const CatMotion &m = motion::cats[b];
        float breath = 0.008f * std::sin(2 * kPi * float(std::fmod(now, m.breath[0])) / m.breath[0] + m.breath[1]);
        float sy = std::min(m.rest - m.press.squash * squash + breath, 1.f); // never taller than the picture itself
        float sx = 1 + m.press.squash * 0.62f * squash - breath * 0.4f;
        pat(c, sx, sy);
        Mat body = Mat::move(c.x, feet) * Mat::scale(sx * m.scale, sy * m.scale) * Mat::move(-m.anchor.x, -m.anchor.y);
        bool happy = !isPrivate && (now < c.happyUntil || excited);
        bool shut = isPrivate || c.knead.shut || now - c.blinkAt < kBlink;
        add(b * PER_CAT + DESK, body, 1, b);
        add(b * PER_CAT + (happy ? EYES_HAPPY : shut ? EYES_CLOSED : EYES_OPEN), body, 1, b);
    }

    void drawPose(int b, float feet) {
        const Cat &c = cats[b];
        const Step &s = c.steps[0];
        float t = float(now - c.stepAt);
        Pose pose = s.pose;
        if (pose == GROOM) { // lick, wipe, lick, wipe: three pictures a second
            constexpr Pose frames[] = {GROOM, GROOM2, GROOM3, GROOM2};
            pose = frames[int(t * 3) % 4];
        }
        Body body = bodyAt(s.move, t, s.dur, s.amp);
        pat(c, body.sx, body.sy);
        const PoseFit &f = fit(b, pose);
        const Image &im = images[size_t(b * PER_CAT + pose)];
        float scale = motion::cats[b].scale * f.scale;
        add(b * PER_CAT + pose,
            Mat::move(c.x + body.dx + f.dx, feet - body.y + f.dy) *
                Mat::scale(body.sx * scale * (f.flip ? -1 : 1), body.sy * scale) *
                Mat::move(-float(im.w) / 2, kPadPx - float(im.h)),
            1, b);
    }

    void draw() {
        sprites.clear();
        owner.clear();
        points.clear();
        ends.clear();
        int n = 0;
        float dip = 0, depth[NK_BREEDS] = {}, squash[NK_BREEDS] = {};
        for (int b = 0; b < NK_BREEDS; b++) {
            if (!cats[b].on) continue;
            n++;
            kneadAt(b, depth[b], squash[b]);
            dip += std::max(depth[b], 0.f) * motion::cats[b].press.dip; // the tray gives a little too
        }
        Mat tray = Mat::move(motion::trays[n - 1].x, motion::trays[n - 1].y + dip);
        add(TRAY_BACK + n - 1, tray, 1, NK_HIT_KEYBOARD);
        for (int b = 0; b < NK_BREEDS; b++) {
            if (!cats[b].on) continue;
            float wide = 1 + 0.014f * std::max(squash[b], 0.f), top = motion::capY + depth[b] * motion::cats[b].press.depth;
            const Image &im = images[size_t(b * PER_CAT + KEYCAP)];
            add(b * PER_CAT + KEYCAP, Mat::move(cats[b].x - float(im.w) / 2 * wide, top + dip) * Mat::scale(wide, 1), 1,
                NK_HIT_KEYBOARD, motion::capClipY - top);
        }
        add(TRAY_FRONT + n - 1, tray, 1, NK_HIT_KEYBOARD);
        for (int b = 0; b < NK_BREEDS; b++) {
            if (!cats[b].on) continue;
            float feet = motion::seatY + depth[b] * motion::cats[b].press.depth + dip;
            const Image &shade = images[size_t(b * PER_CAT + SHADOW)];
            Vec under = motion::cats[b].shadow;
            float high = 0; // smaller while the cat is in the air
            if (!cats[b].steps.empty()) {
                const Step &s = cats[b].steps[0];
                high = clamp01(bodyAt(s.move, float(now - cats[b].stepAt), s.dur, s.amp).y / 70);
            }
            add(b * PER_CAT + SHADOW,
                Mat::move(cats[b].x + under.x, feet + under.y) * Mat::scale(1 - 0.3f * high, 1) *
                    Mat::move(-float(shade.w) / 2, -float(shade.h) / 2),
                1, NK_HIT_NONE);
            if (cats[b].steps.empty()) drawSitting(b, feet, squash[b]);
            else drawPose(b, feet);
        }
        for (const Particle &p : fx) {
            float t = float(now - p.at);
            const Image &im = images[size_t(p.image)];
            float s = p.size / float(std::max(1, std::max(im.w, im.h))) * mix(0.5f, 1, easeOut(t / 0.18f));
            add(p.image,
                Mat::move(p.x, p.y - kFxRise * easeOut(t / 1.1f)) * Mat::scale(s, s) * Mat::move(-im.w / 2.f, -im.h / 2.f),
                1 - clamp01((t - 0.4f) / 1.1f), NK_HIT_NONE);
        }
        addKeycaps();
        placeCurves();
    }
};

struct NkScript {
    enum Kind { DOWN, UP, PET, PRIVATE, PUBLIC };
    struct Event { double at; Kind kind; int what; char shows[8]; };
    std::vector<Event> events;
    size_t next = 0;

    void type(double from, double rate, const std::string &text) {
        for (size_t i = 0; i < text.size(); i++) {
            double at = from + (double(i) + 0.3 * std::sin(double(i) * 2.1)) / rate; // people do not type like a metronome
            int spot = spotForCharacter(text[i]);
            Event down{at, DOWN, spot, {char(std::toupper(text[i]))}};
            const char *name = text[i] == '\n' ? "↵" : text[i] == '\b' ? "⌫" : text[i] == ' ' ? "␣" : nullptr;
            if (name) std::snprintf(down.shows, sizeof down.shows, "%s", name);
            events.push_back(down);
            events.push_back({at + std::min(0.07, 0.45 / rate), UP, spot, {}});
        }
    }
};

extern "C" {

NekoCore *nk_create(uint32_t seed) { return new NekoCore(seed); }
void nk_destroy(NekoCore *c) { delete c; }

int nk_image_count(void) { return IMAGES; }
const char *nk_image_path(int i) { return imagePaths()[size_t(i)].c_str(); }
void nk_set_image(NekoCore *c, int i, int w, int h, const uint8_t *alpha, int stride) {
    Image &im = c->images[size_t(i)];
    im.w = w;
    im.h = h;
    int cols = im.columns(), rows = (h + Image::kCell - 1) / Image::kCell;
    im.mask.assign(size_t(cols * rows), 0);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint8_t &cell = im.mask[size_t(y / Image::kCell * cols + x / Image::kCell)];
            cell = std::max(cell, alpha[y * stride + x]);
        }
}

double nk_scene_width(void) { return motion::sceneW; }
double nk_scene_height(void) { return motion::sceneH; }
double nk_points_per_px(void) { return motion::ptPerPx; }

NkRect nk_content(const NekoCore *c) {
    int n = 0;
    for (auto &cat : c->cats) n += cat.on;
    const Image &tray = c->images[size_t(TRAY_BACK + n - 1)];
    double l = motion::trays[n - 1].x, r = l + tray.w, t = motion::trays[n - 1].y, b = t + tray.h;
    for (int i = 0; i < NK_BREEDS; i++) {
        const Image &im = c->images[size_t(i * PER_CAT + DESK)];
        const CatMotion &m = motion::cats[i];
        if (!c->cats[i].on) continue;
        double left = c->cats[i].x - m.anchor.x * m.scale;
        l = std::min(l, left);
        r = std::max(r, left + im.w * m.scale);
        t = std::min(t, double(motion::seatY - m.anchor.y * m.scale));
    }
    return {l, t, r - l, b - t};
}

void nk_set_cats(NekoCore *c, int mask) {
    for (int b = 0; b < NK_BREEDS; b++) {
        bool on = mask >> b & 1;
        if (on != c->cats[b].on) c->sitDown(b);
        c->cats[b].on = on;
    }
    c->seat();
}
void nk_set_rest_speed(NekoCore *c, double speed) { c->speed = speed; }

void nk_key(NekoCore *c, int spot, int down, const char *shows) { c->key(spot, down != 0, shows); }
void nk_set_letters(NekoCore *c, int on) {
    c->letters = on != 0;
    if (!on) c->keycaps.all.clear();
}
void nk_release_keys(NekoCore *c) { c->releaseKeys(); }
void nk_set_private(NekoCore *c, int on) { c->setPrivate(on != 0); }

void nk_mouse(NekoCore *c, double x, double y) { c->moveMouse(float(x), float(y)); }
void nk_mouse_button(NekoCore *c, int button, int down) { c->mouseButton(button, down != 0); }
void nk_mouse_wheel(NekoCore *c, double notches) { c->mouseWheel(float(notches)); }
double nk_rested(const NekoCore *c, int hand) { return c->rested[size_t(hand)]; }

int nk_tick(NekoCore *c, double now) { return c->tick(now); }
int nk_sprites(NekoCore *c, const NkSprite **out) {
    *out = c->sprites.data();
    return int(c->sprites.size());
}

static bool onCurve(const NkSprite &s, float x, float y) {
    bool inside = false;
    for (int part = 0, i = 0; part < s.paths; part++) {
        int first = i, last = s.ends[part] - 1;
        for (; i <= last; i++) {
            NkPoint a = s.points[i], b = s.points[i < last ? i + 1 : first];
            if (s.image == NK_FILL) {
                if ((a.y > y) != (b.y > y) && x < a.x + (y - a.y) / (b.y - a.y) * (b.x - a.x)) inside = !inside;
            } else if (i < last) {
                float dx = b.x - a.x, dy = b.y - a.y, length2 = dx * dx + dy * dy;
                float t = length2 > 0 ? clamp01(((x - a.x) * dx + (y - a.y) * dy) / length2) : 0;
                if (std::hypot(x - a.x - dx * t, y - a.y - dy * t) <= s.width / 2) return true;
            }
        }
    }
    return inside;
}
int nk_hit(const NekoCore *c, double x, double y) {
    for (size_t i = c->sprites.size(); i-- > 0;) {
        if (c->owner[i] == NK_HIT_NONE) continue;
        const NkSprite &s = c->sprites[i];
        if (s.image < 0) {
            if (onCurve(s, float(x), float(y))) return c->owner[i];
            continue;
        }
        const Image &im = c->images[size_t(s.image)];
        double det = double(s.a) * s.d - double(s.b) * s.c, px = x - s.tx, py = y - s.ty;
        double u = (s.d * px - s.c * py) / det, v = (s.a * py - s.b * px) / det;
        if (u < 0 || v < 0 || u >= im.w || v >= s.rows) continue;
        if (im.mask[size_t(int(v) / Image::kCell * im.columns() + int(u) / Image::kCell)] >= 32) return c->owner[i];
    }
    return NK_HIT_NONE;
}
void nk_hover(NekoCore *c, double x, double y) { c->hover(float(x), float(y)); }
void nk_pet(NekoCore *c, int breed) { c->pet(breed); }

const char *nk_next_sound(NekoCore *c) {
    static const char *const files[] = {"sounds/meow-cheese.wav",  "sounds/mew-cheese.wav",  "sounds/meow-russian.wav",
                                        "sounds/mew-russian.wav", "sounds/meow-ragdoll.wav", "sounds/mew-ragdoll.wav"};
    if (c->sounds.empty()) return nullptr;
    int s = c->sounds.front();
    c->sounds.pop_front();
    return files[s];
}
int nk_purring(const NekoCore *c) {
    for (auto &cat : c->cats)
        if (cat.on && cat.asleep && c->now < cat.purrUntil) return 1;
    return 0;
}

void nk_load_today(NekoCore *c, int day, int64_t count) {
    c->day = day;
    c->count = count;
    c->rollDay();
}
int nk_today(const NekoCore *c, int64_t *count) {
    *count = c->count;
    return c->day;
}

void nk_pose_for_card(NekoCore *c) {
    c->now = 100;
    for (int b = 0; b < NK_BREEDS; b++) {
        c->cats[b].happyUntil = 1000;
        c->cats[b].knead.at = -10;
    }
    c->cats[NK_RUSSIAN].knead.at = c->now - 0.07; // caught in the middle of a knead
    c->draw();
}

void nk_keep_on_screen(double *x, double *y, double w, double h, const NkRect *screens, int count) {
    double bestOverlap = 0, bestDistance = 1e18;
    const NkRect *best = nullptr;
    for (int i = 0; i < count; i++) {
        const NkRect &s = screens[i];
        double ox = std::min(*x + w, s.x + s.w) - std::max(*x, s.x), oy = std::min(*y + h, s.y + s.h) - std::max(*y, s.y);
        double overlap = std::max(0.0, ox) * std::max(0.0, oy);
        double distance = std::hypot(*x + w / 2 - s.x - s.w / 2, *y + h / 2 - s.y - s.h / 2);
        if (!best || overlap > bestOverlap || (overlap == 0 && bestOverlap == 0 && distance < bestDistance)) {
            best = &s;
            bestOverlap = overlap;
            bestDistance = distance;
        }
    }
    if (!best) return;
    *x = std::max(best->x, std::min(*x, best->x + best->w - w));
    *y = std::max(best->y, std::min(*y, best->y + best->h - h));
}

NkScript *nk_script(const char *text) {
    auto *s = new NkScript;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream f(line);
        std::string kind, words;
        double from = 0, to = 0, rate = 1;
        f >> kind >> from;
        if (kind == "type") {
            f >> rate;
            std::getline(f >> std::ws, words);
            for (auto [name, c] : {std::pair("\\n", '\n'), std::pair("\\b", '\b')})
                for (size_t i; (i = words.find(name)) != std::string::npos;) words.replace(i, 2, 1, c);
            s->type(from, rate, words);
        } else if (kind == "keys") {
            f >> to >> rate;
            while (double(words.size()) < (to - from) * rate) words += "the quick brown fox jumps over the lazy dog ";
            words.resize(size_t((to - from) * rate));
            s->type(from, rate, words);
        } else if (kind == "private") {
            f >> to;
            s->events.push_back({from, NkScript::PRIVATE, 0, {}});
            s->events.push_back({to, NkScript::PUBLIC, 0, {}});
        } else if (kind == "pet") {
            f >> words;
            for (int b = 0; b < NK_BREEDS; b++)
                if (words == kBreed[b]) s->events.push_back({from, NkScript::PET, b, {}});
        }
    }
    std::stable_sort(s->events.begin(), s->events.end(), [](auto &a, auto &b) { return a.at < b.at; });
    return s;
}
void nk_script_free(NkScript *s) { delete s; }
void nk_script_play(NkScript *s, NekoCore *c, double t) {
    for (; s->next < s->events.size() && s->events[s->next].at <= t; s->next++) {
        const NkScript::Event &e = s->events[s->next];
        switch (e.kind) {
        case NkScript::DOWN: c->key(e.what, true, e.shows); break;
        case NkScript::UP: c->key(e.what, false, nullptr); break;
        case NkScript::PET: c->pet(e.what); break;
        case NkScript::PRIVATE: c->setPrivate(true); break;
        case NkScript::PUBLIC: c->setPrivate(false); break;
        }
    }
}

} // extern "C"
