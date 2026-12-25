#include "neko.h"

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

enum Pose { DESK, YAWN, GROOM, GROOM2, GROOM3, STRETCH, LOAF, SLEEP, SCARED, STARTLE_AIR, CROUCH, LEAP_UP, LEAP_DOWN, POSES };
constexpr const char *kPoseFile[POSES] = {"desk/body", "yawn", "groom", "groom2", "groom3", "stretch", "loaf", "sleep",
                                          "scared", "startle_air", "crouch", "leap_up", "leap_down"};
struct PoseFit { float dx, dy, scale; bool front; };
struct Press { float downPx, liftPx, otherLiftPx, downS, holdS, upS, settleS, squash, leanDeg; };
struct CatMotion { float scale; Vec anchor, tipL, tipR; float weight, tempo; Press press; PoseFit poses[POSES]; };

#include "motion_data.h"

constexpr const char *kBreed[NK_BREEDS] = {"cheese", "russian", "ragdoll"};
constexpr float kPi = 3.14159265f;
constexpr float kPadPx = 16; // clear margin under every full-body picture

// ── Pictures ──
enum Part { PAW_L = POSES, PAW_R, EYES_OPEN, EYES_CLOSED, EYES_HAPPY, PER_CAT };
enum { BASE = PER_CAT * NK_BREEDS, KEY, KEY_DOWN, SPACE, SPACE_DOWN, HEART, SPARKLE, IMAGES };

const std::array<std::string, IMAGES> &imagePaths() {
    static const std::array<std::string, IMAGES> paths = [] {
        std::array<std::string, IMAGES> p;
        const char *parts[] = {"paw_l", "paw_r", "eyes_open", "eyes_closed", "eyes_happy"};
        for (int b = 0; b < NK_BREEDS; b++) {
            std::string dir = std::string("cats/") + kBreed[b] + "/";
            for (int i = 0; i < POSES; i++) p[b * PER_CAT + i] = dir + kPoseFile[i] + ".png";
            for (int i = PAW_L; i < PER_CAT; i++) p[b * PER_CAT + i] = dir + "desk/" + parts[i - PAW_L] + ".png";
        }
        p[BASE] = "keyboard/base.png";
        p[KEY] = "keyboard/key.png";
        p[KEY_DOWN] = "keyboard/key_down.png";
        p[SPACE] = "keyboard/space.png";
        p[SPACE_DOWN] = "keyboard/space_down.png";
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
    static Mat turn(float deg) {
        float r = deg * kPi / 180, s = std::sin(r), k = std::cos(r);
        return {k, s, -s, k, 0, 0};
    }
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

struct Step { Pose pose; float dur; Move move; float amp; int travel; }; // travel: +1 onto the keyboard, -1 back
constexpr float kForever = 1e9f;

struct Paw {
    double at = -10;    // when it was last told to press
    float from = 0;     // where it was then
    double lift = -10;  // when the other paw pressed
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
    bool onKeyboard = false;
    Paw paw[2];
    int lastPaw = 0;
    float credit = 0;
    double nextBlink = 1, blinkAt = -10;
    double happyUntil = -10, petAt = -10, purrUntil = -10;
    float rub = 0;
};

struct Particle { int image; float x, y, size; double at; };

constexpr double kBlink = 0.13;
constexpr double kRestAfter = 20;                                 // small habits begin
constexpr double kSleepAfter[NK_BREEDS] = {240, 360, 120};
constexpr int kHeldKey = 3;                                       // downs without an up before it counts as holding a key
constexpr float kFxPx = 78, kFxRise = 120;
constexpr double kFxLife = 1.5;

} // namespace

struct NekoCore {
    std::minstd_rand rng;
    std::array<Image, IMAGES> images;
    std::array<Cat, NK_BREEDS> cats;
    std::vector<double> keyDownUntil = std::vector<double>(std::size(motion::keys) + 1, -10.0); // last = space
    std::vector<Particle> fx;
    std::vector<NkSprite> sprites;
    std::vector<int> owner; // per sprite: breed, keyboard or none
    std::deque<int> sounds;
    std::deque<double> recent; // presses in the last five seconds
    double now = 0, idle = 0, speed = 1, nextHabit = 0;
    double lastDown = -10, streakFrom = 0, nextSparkle = 0;
    int outstanding = 0;
    bool started = false, excited = false;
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
        cats[b].onKeyboard = cats[b].asleep = cats[b].waking = false;
        cats[b].wakeAt = 0;
    }

    // Where the cat's feet are: at its seat (0) or on the keyboard (1), and how high the leap is.
    void feet(const Cat &c, float &k, float &arc) const {
        k = c.onKeyboard ? 1.f : 0.f;
        arc = 0;
        if (c.steps.empty() || !c.steps[0].travel) return;
        float p = clamp01(float(now - c.stepAt) / c.steps[0].dur);
        k = c.steps[0].travel > 0 ? p : 1 - p;
        arc = std::sin(kPi * p) * 90;
    }

    void advance(int b) {
        Cat &c = cats[b];
        while (!c.steps.empty() && now - c.stepAt >= c.steps[0].dur) {
            Step s = c.steps[0];
            if (s.travel) c.onKeyboard = s.travel > 0;
            c.stepAt += s.dur;
            c.steps.erase(c.steps.begin());
            if (c.steps.empty()) sitDown(b);
        }
    }

    void goToSleep(int b) {
        cats[b].asleep = true;
        cats[b].purrUntil = now + 25;
        if (motion::cats[b].poses[SLEEP].front)
            play(b, {{YAWN, 1.5f, STRETCH_UP, 0.05f, 0}, {CROUCH, 0.35f, SQUASH, 0.08f, 0}, {LEAP_UP, 0.45f, REST, 0, 1},
                     {LOAF, 0.3f, SQUASH, 0.12f, 0}, {LOAF, 1.6f, BREATHE, 0.03f, 0}, {SLEEP, 0.45f, MELT, 0.1f, 0},
                     {SLEEP, kForever, BREATHE, 0.03f, 0}});
        else
            play(b, {{YAWN, 1.5f, STRETCH_UP, 0.05f, 0}, {LOAF, 0.4f, MELT, 0.1f, 0}, {LOAF, 2.2f, BREATHE, 0.03f, 0},
                     {SLEEP, 0.45f, MELT, 0.1f, 0}, {SLEEP, kForever, BREATHE, 0.03f, 0}});
    }

    void wake(int b) {
        Cat &c = cats[b];
        c.wakeAt = 0;
        c.asleep = false;
        c.waking = true;
        c.purrUntil = now;
        float k, arc;
        feet(c, k, arc);
        c.onKeyboard = k > 0.5f;
        if (c.onKeyboard)
            play(b, {{c.startled ? STARTLE_AIR : SCARED, 0.14f, HOP, 24, 0}, {LEAP_DOWN, 0.26f, REST, 0, -1}});
        else if (c.startled)
            play(b, {{STARTLE_AIR, 0.42f, HOP, 70, 0}});
        else
            play(b, {{LOAF, 0.2f, STRETCH_UP, 0.12f, 0}});
    }

    void habit(int b) {
        float dice = random(0, 1);
        if (dice < 0.45f) play(b, {{GROOM, 4.f, REST, 0, 0}});
        else if (dice < 0.7f && !motion::cats[b].poses[STRETCH].front) play(b, {{STRETCH, 1.7f, STRETCH_UP, 0.06f, 0}});
        else play(b, {{YAWN, 1.7f, STRETCH_UP, 0.05f, 0}});
    }

    // ── Kneading ── (everything about how one cat presses a key: kneadPress, kneading, drawKneader, drawPaws)
    float sincePress(int b, int side) const { return float(now - cats[b].paw[side].at) / motion::cats[b].tempo; }
    float pawLift(int b, int side) const { // up is positive
        const Press &m = motion::cats[b].press;
        float t = sincePress(b, side);
        if (t < m.downS) return mix(cats[b].paw[side].from, -m.downPx, easeOut(t / m.downS));
        t -= m.downS;
        if (t < m.holdS) return -m.downPx;
        t -= m.holdS;
        if (t < m.upS) return mix(-m.downPx, m.liftPx, smooth(t / m.upS));
        t -= m.upS;
        if (t < m.settleS) return mix(m.liftPx, 0, smooth(t / m.settleS));
        float o = float(now - cats[b].paw[side].lift) / motion::cats[b].tempo / (m.downS + m.holdS + m.upS);
        return o < 1 ? std::sin(kPi * o) * m.otherLiftPx : 0;
    }
    float weightOn(int b, int side) const { // 0..1
        const Press &m = motion::cats[b].press;
        float t = sincePress(b, side);
        if (t < m.downS) return easeOut(t / m.downS);
        return 1 - smooth((t - m.downS - m.holdS) / m.upS);
    }
    bool pawBusy(int b, int side) const {
        const Press &m = motion::cats[b].press;
        return sincePress(b, side) < m.downS + m.holdS + m.upS * 0.5f;
    }
    bool kneading(int b) const {
        const Press &m = motion::cats[b].press;
        float tail = (m.downS + m.holdS + m.upS + m.settleS) * motion::cats[b].tempo + 0.05f;
        for (auto &p : cats[b].paw)
            if (now - std::max(p.at, p.lift) < tail) return true;
        return false;
    }

    size_t keyUnder(int b, int side) const {
        const CatMotion &m = motion::cats[b];
        Vec tip = side ? m.tipR : m.tipL;
        float x = cats[b].x + (tip.x - m.anchor.x) * m.scale, y = motion::seatY + (tip.y - m.anchor.y) * m.scale;
        size_t best = 0;
        float bestD = 1e18f;
        auto consider = [&](size_t i, Vec at, const Image &im) {
            float w = float(im.w), h = float(im.h);
            float dx = std::max({at.x - x, 0.f, x - at.x - w}), dy = std::max({at.y - y, 0.f, y - at.y - h});
            float d = (dx * dx + dy * dy) * 1000 + std::hypot(x - at.x - w / 2, y - at.y - h / 2);
            if (d < bestD) { bestD = d; best = i; }
        };
        for (size_t i = 0; i < std::size(motion::keys); i++) consider(i, motion::keys[i], images[KEY]);
        consider(std::size(motion::keys), motion::space, images[SPACE]);
        return best;
    }
    void kneadPress(int b) {
        Cat &c = cats[b];
        int side = b == NK_CHEESE && random(0, 1) < 0.3f ? c.lastPaw : 1 - c.lastPaw;
        if (pawBusy(b, side) && !pawBusy(b, 1 - side)) side = 1 - side;
        Paw &p = c.paw[side];
        p.from = pawLift(b, side);
        p.at = now;
        if (!pawBusy(b, 1 - side)) c.paw[1 - side].lift = now;
        c.lastPaw = side;
        const CatMotion &m = motion::cats[b];
        keyDownUntil[keyUnder(b, side)] = now + (m.press.downS + m.press.holdS) * m.tempo;
    }

    void press() {
        // Each press gives every cat credit by temperament; the one with the most kneads. A little noise keeps
        // cheese and ragdoll loose, while russian keeps its steady turn.
        int who = -1;
        float best = -1e9f, total = 0;
        for (int b = 0; b < NK_BREEDS; b++) {
            Cat &c = cats[b];
            if (!c.on || !c.steps.empty()) continue;
            c.credit += motion::cats[b].weight;
            total += motion::cats[b].weight;
            float score = c.credit + (b == NK_RUSSIAN ? 0 : random(-2, 2));
            if (pawBusy(b, 0) && pawBusy(b, 1)) score -= 100;
            if (score > best) { best = score; who = b; }
        }
        if (who < 0) { // everyone is still waking up: the key itself answers
            keyDownUntil[size_t(random(0, float(std::size(motion::keys)) - 0.01f))] = now + 0.12;
            return;
        }
        Cat &c = cats[who];
        c.credit -= total;
        kneadPress(who);
    }

    void typed(int n) {
        count += n;
        idle = 0;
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

        for (int i = 0; i < n; i++) {
            recent.push_back(now);
            press();
        }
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

    int tick(double t, int downs, int ups) {
        double dt = started ? std::max(0.0, t - now) : 0;
        started = true;
        if (int64_t(t) != int64_t(now) || !day) rollDay();
        now = t;
        idle += dt * speed;
        for (auto &c : cats) c.rub = std::max(0.f, c.rub - float(dt) * 120);

        // A held key keeps repeating without coming back up. Only its first few repeats knead.
        if (now - lastDown > 0.7) outstanding = 0;
        int n = std::min(downs, std::max(0, kHeldKey - outstanding));
        if (downs) lastDownSeen(n);
        outstanding = ups ? 0 : outstanding + downs;

        for (int b = 0; b < NK_BREEDS; b++) {
            Cat &c = cats[b];
            if (!c.on) continue;
            if (c.wakeAt > 0 && now >= c.wakeAt) wake(b);
            advance(b);
            if (now >= c.nextBlink) {
                c.blinkAt = now;
                c.nextBlink = now + random(2.5f, 6);
            }
            if (!c.asleep && c.steps.empty() && idle >= kSleepAfter[b]) goToSleep(b);
        }
        if (idle >= kRestAfter && idle >= nextHabit) {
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
        fx.erase(std::remove_if(fx.begin(), fx.end(), [&](const Particle &p) { return now - p.at > kFxLife; }), fx.end());

        draw();
        return liveliness();
    }
    void lastDownSeen(int n) {
        if (n > 0) typed(n);
        else lastDown = now, idle = 0; // still holding the key: someone is there
    }

    int liveliness() const {
        if (!fx.empty()) return NK_LIVELY;
        for (int b = 0; b < NK_BREEDS; b++) {
            const Cat &c = cats[b];
            if (!c.on) continue;
            if (c.wakeAt > 0 || now - c.petAt < 0.6) return NK_LIVELY;
            if (!c.steps.empty() && c.steps[0].move != BREATHE && !(c.steps[0].move == REST && !c.steps[0].travel))
                return NK_LIVELY;
            if (kneading(b)) return NK_LIVELY;
        }
        for (double until : keyDownUntil)
            if (now < until + 0.05) return NK_LIVELY;
        return NK_SLOW;
    }

    // ── Drawing ──
    void add(int image, const Mat &m, float alpha, int who) {
        sprites.push_back({image, m.a, m.b, m.c, m.d, m.tx, m.ty, alpha});
        owner.push_back(who);
    }

    void drawKneader(int b) {
        const Cat &c = cats[b];
        const CatMotion &m = motion::cats[b];
        float l = weightOn(b, 0), r = weightOn(b, 1);
        float breathe = 0.5f - 0.5f * std::cos(2 * kPi * float(now) / 3.4f + b * 1.7f);
        float sy = 1 + 0.010f * breathe - m.press.squash * std::max(l, r), sx = 1 - (sy - 1) * 0.6f;
        float petted = float(now - c.petAt);
        if (petted < 0.5f) {
            Body nudge = bodyAt(SQUASH, petted, 0.5f, 0.06f);
            sy *= nudge.sy;
            sx *= nudge.sx;
        }
        const PoseFit &fit = m.poses[DESK];
        Mat body = Mat::move(c.x + fit.dx, motion::seatY + fit.dy) * Mat::turn((r - l) * m.press.leanDeg) *
                   Mat::scale(sx * m.scale, sy * m.scale) * Mat::move(-m.anchor.x, -m.anchor.y);
        int base = b * PER_CAT;
        add(base + DESK, body, 1, b);
        bool happy = now < c.happyUntil || excited;
        bool shut = now - c.blinkAt < kBlink;
        add(base + (happy ? EYES_HAPPY : shut ? EYES_CLOSED : EYES_OPEN), body, 1, b);
    }

    void drawPaws(int b) {
        const CatMotion &m = motion::cats[b];
        for (int side = 0; side < 2; side++)
            add(b * PER_CAT + PAW_L + side,
                Mat::move(cats[b].x, motion::seatY - pawLift(b, side)) * Mat::scale(m.scale, m.scale) *
                    Mat::move(-m.anchor.x, -m.anchor.y),
                1, b);
    }

    void drawPose(int b) {
        const Cat &c = cats[b];
        const Step &s = c.steps[0];
        float t = float(now - c.stepAt), k, arc;
        Pose pose = s.pose;
        if (pose == GROOM) { // lick, wipe, lick, wipe: three pictures a second
            constexpr Pose frames[] = {GROOM, GROOM2, GROOM3, GROOM2};
            pose = frames[int(t * 3) % 4];
        }
        Body body = bodyAt(s.move, t, s.dur, s.amp);
        float petted = float(now - c.petAt);
        if (petted < 0.5f) {
            Body nudge = bodyAt(SQUASH, petted, 0.5f, 0.06f);
            body.sx *= nudge.sx;
            body.sy *= nudge.sy;
        }
        feet(c, k, arc);
        const CatMotion &m = motion::cats[b];
        const PoseFit &fit = m.poses[pose];
        const Image &im = images[size_t(b * PER_CAT + pose)];
        float scale = m.scale * fit.scale;
        add(b * PER_CAT + pose,
            Mat::move(c.x + body.dx + fit.dx, mix(motion::seatY, motion::napY, k) - arc - body.y + fit.dy) *
                Mat::scale(body.sx * scale, body.sy * scale) * Mat::move(-im.w / 2.f, kPadPx - im.h),
            1, b);
    }

    bool inFront(const Cat &c) const {
        float k, arc;
        feet(c, k, arc);
        return k > 0.5f;
    }

    void draw() {
        sprites.clear();
        owner.clear();
        for (int b = 0; b < NK_BREEDS; b++) {
            if (!cats[b].on || inFront(cats[b])) continue;
            if (cats[b].steps.empty()) drawKneader(b);
            else drawPose(b);
        }
        add(BASE, Mat::move(motion::base.x, motion::base.y), 1, NK_HIT_KEYBOARD);
        for (size_t i = 0; i < keyDownUntil.size(); i++) {
            bool isSpace = i == std::size(motion::keys), down = now < keyDownUntil[i];
            Vec at = isSpace ? motion::space : motion::keys[i];
            add((isSpace ? SPACE : KEY) + down, Mat::move(at.x, at.y + (down ? motion::keyDownPx : 0)), 1, NK_HIT_KEYBOARD);
        }
        for (int b = 0; b < NK_BREEDS; b++)
            if (cats[b].on && cats[b].steps.empty()) drawPaws(b);
        for (int b = 0; b < NK_BREEDS; b++)
            if (cats[b].on && inFront(cats[b])) drawPose(b);
        for (const Particle &p : fx) {
            float t = float(now - p.at);
            const Image &im = images[size_t(p.image)];
            float s = p.size / float(std::max(1, std::max(im.w, im.h))) * mix(0.5f, 1, easeOut(t / 0.18f));
            add(p.image,
                Mat::move(p.x, p.y - kFxRise * easeOut(t / 1.1f)) * Mat::scale(s, s) * Mat::move(-im.w / 2.f, -im.h / 2.f),
                1 - clamp01((t - 0.4f) / 1.1f), NK_HIT_NONE);
        }
    }
};

struct NkScript {
    struct Keys { double from, to, rate; };
    struct Pet { double at; int breed; };
    std::vector<Keys> keys;
    std::deque<Pet> pets;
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
    const Image &base = c->images[BASE];
    double l = motion::base.x, r = l + base.w, t = motion::base.y, b = t + base.h;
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
        c->cats[b].credit = 0;
    }
    c->seat();
}
void nk_set_rest_speed(NekoCore *c, double speed) { c->speed = speed; }

int nk_tick(NekoCore *c, double now, int downs, int ups) { return c->tick(now, downs, ups); }
int nk_sprites(NekoCore *c, const NkSprite **out) {
    *out = c->sprites.data();
    return int(c->sprites.size());
}

int nk_hit(const NekoCore *c, double x, double y) {
    for (size_t i = c->sprites.size(); i-- > 0;) {
        if (c->owner[i] == NK_HIT_NONE) continue;
        const NkSprite &s = c->sprites[i];
        const Image &im = c->images[size_t(s.image)];
        double det = double(s.a) * s.d - double(s.b) * s.c, px = x - s.tx, py = y - s.ty;
        double u = (s.d * px - s.c * py) / det, v = (s.a * py - s.b * px) / det;
        if (u < 0 || v < 0 || u >= im.w || v >= im.h) continue;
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
        const Press &p = motion::cats[b].press;
        c->cats[b].paw[b % 2].at = c->now - (p.downS + p.holdS + p.upS) * motion::cats[b].tempo;
    }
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
        std::string kind, name;
        f >> kind;
        if (kind == "keys") {
            NkScript::Keys k{};
            f >> k.from >> k.to >> k.rate;
            s->keys.push_back(k);
        } else if (kind == "pet") {
            double at = 0;
            f >> at >> name;
            for (int b = 0; b < NK_BREEDS; b++)
                if (name == kBreed[b]) s->pets.push_back({at, b});
        }
    }
    return s;
}
int64_t nk_script_keys(const NkScript *s, double t) {
    double n = 0;
    for (auto &k : s->keys) {
        if (t < k.from) continue;
        double e = (std::min(t, k.to) - k.from) * k.rate;
        n += std::floor(std::max(0.0, e + 0.3 * std::sin(e * 2.1))); // people do not type like a metronome
    }
    return int64_t(n);
}
int nk_script_pet(NkScript *s, double t) {
    if (s->pets.empty() || t < s->pets.front().at) return -1;
    int b = s->pets.front().breed;
    s->pets.pop_front();
    return b;
}

} // extern "C"
