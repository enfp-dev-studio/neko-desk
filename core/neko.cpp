#include "neko.h"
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
struct Placed { const char *picture; Vec at; };                 // where its top left corner goes on a cat's own square
struct CatsKey { float upTo; bool paws[2]; Vec letter; };       // `upTo`: see column in keys.h; which paws reach it; where its letter pops up

#include "motion_data.h"

constexpr const char *kBreed[NK_BREEDS] = {"cheese", "russian", "ragdoll"};
constexpr float kPi = 3.14159265f;
constexpr double kFrame = 1 / 60.;
constexpr int KEYS = NK_KEYS;
static_assert(sizeof motion::keys / sizeof *motion::keys == KEYS, "motion.json and neko.h disagree about the keys");

// ── Pictures ── every piece is cut out of a square that is the same for all of them, so laying one over another just fits
enum Paw { LEFT, RIGHT, PAWS };
enum { RESTING, ONE_PAW = 1 + 2 * KEYS };                       // of one paw: at rest, then on its way to and down on every key
enum Part { BODY, EYES, EYES_BLINK, EYES_JOY, EYES_SLEEP, MOUTH, MOUTH_JOY, ASLEEP, PAW, PARTS = PAW + PAWS * ONE_PAW };

struct Library {
    std::vector<std::string> paths;
    std::vector<Vec> at;
    int cats[NK_BREEDS][PARTS], keyboard, keys[KEYS][2], letter, heart, sparkle;

    int add(const std::string &name) {
        Vec place{0, 0};
        for (const Placed &p : motion::places)
            if (name == p.picture) place = p.at;
        paths.push_back(name + ".png");
        at.push_back(place);
        return int(paths.size()) - 1;
    }
    Library() {
        static constexpr const char *parts[PAW] = {"body", "eyes_open", "eyes_blink", "eyes_joy", "eyes_sleep", "mouth", "mouth_joy", "asleep"};
        static constexpr const char *sides[PAWS] = {"left", "right"};
        for (int b = 0; b < NK_BREEDS; b++) {
            std::string dir = std::string("scene/") + kBreed[b] + "/";
            for (int i = 0; i < PAW; i++) cats[b][i] = add(dir + parts[i]);
            for (int p = 0; p < PAWS; p++) {
                int *of = &cats[b][PAW + p * ONE_PAW];
                std::string side = dir + sides[p];
                of[RESTING] = add(side + "_up");
                for (int k = 0; k < KEYS; k++) {
                    bool reaches = motion::keys[k].paws[p];
                    of[1 + 2 * k] = reaches ? add(side + "_mid" + std::to_string(k + 1)) : -1;
                    of[2 + 2 * k] = reaches ? add(side + "_down" + std::to_string(k + 1)) : -1;
                }
            }
        }
        keyboard = add("scene/keyboard/base");
        for (int k = 0; k < KEYS; k++) {
            keys[k][0] = add("scene/keyboard/key" + std::to_string(k + 1) + "_up");
            keys[k][1] = add("scene/keyboard/key" + std::to_string(k + 1) + "_down");
        }
        letter = add("scene/keyboard/letter");
        heart = add("fx/heart");
        sparkle = add("fx/sparkle");
    }
};
const Library &library() {
    static const Library all;
    return all;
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
    static Mat move(Vec v) { return move(v.x, v.y); }
    static Mat scale(float s) { return {s, 0, 0, s, 0, 0}; }
    static Mat turn(float r) { return {std::cos(r), std::sin(r), -std::sin(r), std::cos(r), 0, 0}; }
    Mat operator*(const Mat &m) const { // apply m first
        return {a * m.a + c * m.b, b * m.a + d * m.b, a * m.c + c * m.d, b * m.c + d * m.d,
                a * m.tx + c * m.ty + tx, b * m.tx + d * m.ty + ty};
    }
    Vec operator*(Vec v) const { return {a * v.x + c * v.y + tx, b * v.x + d * v.y + ty}; }
};
float clamp01(float v) { return std::min(1.f, std::max(0.f, v)); }
float smooth(float p) { p = clamp01(p); return p * p * (3 - 2 * p); }
float easeOut(float p) { p = 1 - clamp01(p); return 1 - p * p; }
float mix(float a, float b, float k) { return a + (b - a) * k; }

/// Something that is knocked, swings and comes to rest.
struct Swing {
    float at = 0, speed = 0;
    void step(float dt, const float (&how)[3]) { // how quick, how soon at rest, how far a knock takes it
        float k = how[0], z = how[1], e = std::exp(-z * dt), c = std::cos(k * dt), s = std::sin(k * dt), b = (speed + z * at) / k;
        speed = e * ((b * k - z * at) * c - (at * k + z * b) * s);
        at = e * (at * c + b * s);
    }
    void knock(float times, const float (&how)[3]) { speed += times * how[2] * how[0]; }
    bool moving() const { return std::fabs(at) > 0.15f || std::fabs(speed) > 4; }
};

// A front paw. At rest, on its way to a key and down on it are pictures of their own; nothing is stretched or turned.
struct PawState {
    int key = -1;       // -1 at rest
    bool again = false; // the key was down already and has to come up first
    double at = -10, lifted = 0; // when it went for the key; when it began to leave it, 0 before that
};
enum class Mood { AWAKE, YAWNING, DROWSY, ASLEEP };

struct Cat {
    bool on = true;
    float x = 0;     // of the left edge of its square
    int rank = 0;    // among those that are here, from the left
    PawState paws[PAWS];
    struct Coming { double at; int key; }; // presses on their way to this cat: each one is a frame later than its neighbour
    std::deque<Coming> coming;
    Swing down, aside;
    Vec gaze{0, 0};
    Mood mood = Mood::AWAKE;
    double since = 0;    // of the mood
    double wakeAt = 0;   // > 0 while waiting to be woken
    bool startled = false;
    double nextBlink = 1, blinkAt = -10;
    double happyUntil = -10, petAt = -10, purrUntil = -10;
    float rub = 0;
    bool asleep() const { return mood == Mood::DROWSY || mood == Mood::ASLEEP; }
};

struct Letter {
    char shows[16]; // UTF-8; gone together with its keycap
    Vec at;
    double born;
};
struct Particle { int image; float x, y, size; double at; };

constexpr int kPressed = 5, kLeaving = 2;        // frames a paw stays down at least, and takes to leave
constexpr double kJustPressed = 0.12;            // too soon to go for another key: the other paw takes it
constexpr double kBlink = 0.1;
constexpr double kRestAfter = 20;                // yawns begin
constexpr double kSleepAfter[NK_BREEDS] = {240, 360, 120};
constexpr double kYawn = 1.9, kDrowsy = 1.6;
constexpr double kLetterLife = 0.62, kLetterFade = 0.22;
constexpr size_t kLetters = 16;
constexpr float kFxPx = 78, kFxRise = 100;
constexpr double kFxLife = 1.5;

int framesSince(double at, double now) { return int(std::floor((now - at) / kFrame + 0.5)); }

} // namespace

int catsKeyAt(float column) {
    int k = 0;
    while (k < KEYS - 1 && column >= motion::keys[k].upTo) k++;
    return k;
}

struct NekoCore {
    std::minstd_rand rng;
    std::vector<Image> images{library().paths.size()};
    std::array<Cat, NK_BREEDS> cats;
    std::vector<Particle> fx;
    std::deque<Letter> letters;
    std::vector<NkSprite> sprites;
    std::vector<int> owner; // per sprite: breed, keyboard or none
    std::deque<int> sounds;
    std::deque<double> recent; // presses in the last five seconds
    double now = 0, idle = 0, speed = 1, nextYawn = 0;
    double lastDown = -10, streakFrom = 0, nextSparkle = 0;
    struct Pressed { int key; char shows[16]; };
    std::vector<Pressed> pressed;     // since the last tick
    int clicks = 0;                   // since the last tick
    bool showLetters = true;
    double lastLetter[KEYS] = {};
    int fan[KEYS] = {};               // quick letters of one key fan out, so that they stay readable
    int lastKey = 0;                  // the cats' key that a sleeper wakes up to
    std::array<int, KEYS> held{};     // real keys that are down, for each of the cats' keys
    Vec pointer{0, 0};
    bool pointerKnown = false;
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
            if (c.on) {
                c.x = (motion::sceneW - motion::side - float(n - 1) * motion::gap) / 2 + float(i) * motion::gap;
                c.rank = i++;
            }
    }

    // ── Moods ──
    void feel(Cat &c, Mood mood) {
        c.mood = mood;
        c.since = now;
    }
    void sitUp(Cat &c) {
        if (c.mood != Mood::AWAKE) feel(c, Mood::AWAKE);
        c.wakeAt = 0;
    }
    void wake(Cat &c) {
        sitUp(c);
        c.purrUntil = now;
        c.down.knock(c.startled ? -2.6f : -1.2f, motion::down); // up with a start, or just up
        c.coming.assign(1, {now, lastKey}); // the press that woke it
    }

    // ── Paws ──
    bool busy(const PawState &p, int key) const {
        return p.key >= 0 && p.key != key && (now - p.at < kJustPressed || (!p.lifted && held[size_t(p.key)] > 0));
    }
    int pawFor(const Cat &c, int key) const {
        const bool *reaches = motion::keys[key].paws;
        for (int p = 0; p < PAWS; p++)
            if (reaches[p] && c.paws[p].key == key) return p; // there already
        for (int p = 0; p < PAWS; p++)
            if (reaches[p] && !busy(c.paws[p], key)) return p;
        return reaches[LEFT] ? LEFT : RIGHT;
    }
    void press(Cat &c, int paw, int key) {
        PawState &p = c.paws[paw];
        p = {key, p.key == key, now, 0};
        c.down.knock(1, motion::down);
        c.aside.knock(KEYS > 1 ? 2.f * float(key) / (KEYS - 1) - 1 : 0, motion::aside);
    }
    void movePaws(Cat &c) {
        while (!c.coming.empty() && c.coming.front().at <= now + kFrame / 4) {
            int key = c.coming.front().key;
            c.coming.pop_front();
            if (key >= 0) {
                press(c, pawFor(c, key), key);
            } else { // a click: both paws, each on the key at its side
                press(c, LEFT, 0);
                press(c, RIGHT, KEYS - 1);
            }
        }
        for (PawState &p : c.paws) {
            if (p.key < 0) continue;
            if (!p.lifted && framesSince(p.at, now) > kPressed && !held[size_t(p.key)]) p.lifted = now;
            if (p.lifted && framesSince(p.lifted, now) >= kLeaving) p = {};
        }
    }

    // ── Keys and the mouse ──
    void key(int k, bool down, const char *shows) {
        if (isPrivate || k < 0 || k >= KEYS) return;
        held[size_t(k)] = std::max(0, held[size_t(k)] + (down ? 1 : -1));
        if (!down) return;
        Pressed p{k, {}};
        if (shows) std::snprintf(p.shows, sizeof p.shows, "%s", shows);
        pressed.push_back(p);
    }
    void releaseKeys() { held.fill(0); }
    void setPrivate(bool on) {
        if (on == isPrivate) return;
        isPrivate = on;
        pressed.clear();
        letters.clear();
        releaseKeys();
        for (Cat &c : cats) {
            c.coming.clear();
            if (c.mood == Mood::YAWNING) sitUp(c);
        }
        draw(); // nothing may still point at the letters
    }
    void setLetters(bool on) {
        showLetters = on;
        if (!on) letters.clear();
        draw();
    }

    void typed() {
        count += int64_t(pressed.size());
        idle = 0;
        nextYawn = kRestAfter;
        if (now - lastDown > 1) { streakFrom = now; recent.clear(); }
        lastDown = now;
        lastKey = pressed.back().key;

        std::vector<Cat *> sleepers;
        for (Cat &c : cats)
            if (c.on && c.asleep() && c.wakeAt == 0) sleepers.push_back(&c);
        std::shuffle(sleepers.begin(), sleepers.end(), rng);
        for (size_t i = 0; i < sleepers.size(); i++) { // one after another, the first with a start
            sleepers[i]->startled = i == 0;
            sleepers[i]->wakeAt = now + 0.08 * double(i);
        }
        for (const Pressed &p : pressed) {
            recent.push_back(now);
            if (showLetters && *p.shows) popUp(p);
            for (Cat &c : cats) {
                if (!c.on || c.asleep()) continue;
                sitUp(c);
                c.coming.push_back({now + c.rank * kFrame, p.key});
            }
        }
        pressed.clear();
    }
    void clicked() {
        if (!isPrivate) {
            idle = 0;
            nextYawn = kRestAfter;
            for (Cat &c : cats)
                if (c.on && !c.asleep()) sitUp(c), c.coming.push_back({now + c.rank * kFrame, -1});
        }
        clicks = 0;
    }
    void popUp(const Pressed &p) {
        int n = 0;
        for (Cat &c : cats) n += c.on;
        const Cat *front = nullptr;
        for (Cat &c : cats)
            if (c.on && c.rank == (n - 1) / 2) front = &c;
        size_t k = size_t(p.key);
        fan[k] = now - lastLetter[k] < 0.4 ? (fan[k] + 1) % 3 : 0;
        lastLetter[k] = now;
        float along = fan[k] == 0 ? 0 : fan[k] == 1 ? motion::fan : -motion::fan;
        Letter l{};
        std::snprintf(l.shows, sizeof l.shows, "%s", p.shows);
        l.at = {front->x + motion::keys[k].letter.x + along, motion::squareY + motion::keys[k].letter.y + along * motion::slope};
        l.born = now;
        letters.push_back(l);
        if (letters.size() > kLetters) letters.pop_front();
    }

    // ── Petting and effects ──
    void sparkle(int image, const Cat &c, float from, float to) {
        fx.push_back({image, c.x + motion::head.x + random(from, to), motion::squareY + motion::head.y, kFxPx * random(0.85f, 1.1f), now});
    }
    void pet(int b) {
        Cat &c = cats[size_t(b)];
        if (!c.on) return;
        c.petAt = now;
        c.happyUntil = now + 1.8;
        sparkle(library().heart, c, -90, -30);
        sparkle(library().heart, c, 30, 90);
        if (c.asleep()) {
            c.purrUntil = now + 12;
            return;
        }
        sounds.push_back(b * 2 + (random(0, 1) < 0.5f));
        c.down.knock(0.8f, motion::down);
        sitUp(c);
        idle = 0;
        nextYawn = kRestAfter;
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

    // ── Eyes ──
    bool happy(const Cat &c) const { return !isPrivate && (now < c.happyUntil || excited); }
    /// How far the face turns towards the pointer.
    Vec lookAt(const Cat &c) const {
        if (!pointerKnown || isPrivate || c.mood != Mood::AWAKE || happy(c)) return {0, 0};
        float dx = pointer.x - c.x - motion::face.x, dy = pointer.y - motion::squareY - motion::face.y;
        float away = std::sqrt(dx * dx + dy * dy + motion::nearby * motion::nearby);
        return {motion::gaze.x * dx / away, motion::gaze.y * dy / away};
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

        if (!pressed.empty()) typed();
        if (clicks) clicked();
        for (int keys : held)
            if (keys) idle = 0; // holding a key: someone is there

        bool moving = false;
        for (int b = 0; b < NK_BREEDS; b++) {
            Cat &c = cats[size_t(b)];
            c.rub = std::max(0.f, c.rub - float(dt) * 120);
            if (!c.on) continue;
            if (c.wakeAt > 0 && now >= c.wakeAt) wake(c);
            if (c.mood == Mood::YAWNING && now - c.since >= kYawn) sitUp(c);
            if (c.mood == Mood::DROWSY && now - c.since >= kDrowsy) feel(c, Mood::ASLEEP);
            if (!c.asleep() && idle >= kSleepAfter[b]) {
                feel(c, Mood::DROWSY);
                c.purrUntil = now + 25;
            }
            movePaws(c);
            c.down.step(float(dt), motion::down);
            c.aside.step(float(dt), motion::aside);
            Vec want = lookAt(c);
            float k = 1 - std::exp(-12 * float(dt));
            c.gaze = {mix(c.gaze.x, want.x, k), mix(c.gaze.y, want.y, k)};
            if (now >= c.nextBlink) {
                c.blinkAt = now;
                c.nextBlink = now + random(2.5f, 6);
            }
            moving = moving || c.down.moving() || c.aside.moving() || !c.coming.empty() || c.wakeAt > 0 || c.mood == Mood::YAWNING ||
                     c.mood == Mood::DROWSY || std::hypot(want.x - c.gaze.x, want.y - c.gaze.y) > 0.1f;
            for (const PawState &p : c.paws) moving = moving || (p.key >= 0 && (p.lifted || !held[size_t(p.key)] || now - p.at < 0.2));
        }
        if (!isPrivate && idle >= kRestAfter && idle >= nextYawn) {
            nextYawn = idle + random(9, 20);
            std::vector<Cat *> free;
            for (Cat &c : cats)
                if (c.on && c.mood == Mood::AWAKE) free.push_back(&c);
            if (!free.empty()) feel(*free[size_t(random(0, float(free.size()) - 0.01f))], Mood::YAWNING);
        }

        while (!recent.empty() && now - recent.front() > 5) recent.pop_front();
        bool fast = now - lastDown < 1 && now - streakFrom > 5 && recent.size() >= 20;
        if (fast && (!excited || now >= nextSparkle)) {
            for (Cat &c : cats)
                if (c.on && !c.asleep()) sparkle(library().sparkle, c, -130, -30), sparkle(library().sparkle, c, 30, 130);
            nextSparkle = now + 4;
        }
        excited = fast;
        while (!letters.empty() && now - letters.front().born >= kLetterLife) letters.pop_front();
        fx.erase(std::remove_if(fx.begin(), fx.end(), [&](const Particle &p) { return now - p.at > kFxLife; }), fx.end());

        draw();
        return moving || !fx.empty() || !letters.empty() ? NK_LIVELY : NK_SLOW;
    }

    // ── Drawing ──
    void add(int image, const Mat &m, float alpha, int who) {
        sprites.push_back({image, m.a, m.b, m.c, m.d, m.tx, m.ty, alpha, nullptr, 0, 0});
        owner.push_back(who);
    }
    void part(int image, const Mat &square, int who) { add(image, square * Mat::move(library().at[size_t(image)]), 1, who); }

    /// The body gives way: by `v` at a height of motion::reach, more above it, and not at all at the line where the keyboard begins.
    static Mat lean(Vec v) {
        float x = v.x / motion::reach, y = v.y / motion::reach, line = motion::edge.y - motion::slope * motion::edge.x;
        return {1 + x * motion::slope, y * motion::slope, -x, 1 - y, x * line, y * line};
    }

    void drawCat(int b) {
        const Cat &c = cats[size_t(b)];
        const int *has = library().cats[b];
        Mat square = Mat::move(c.x, motion::squareY);
        float t = float(now - c.since), breath = std::sin(float(std::fmod(now, 2 * kPi / 2.2)) * 2.2f);
        bool pushed[KEYS] = {};
        int paw[PAWS] = {RESTING, RESTING};
        for (int p = 0; p < PAWS; p++) {
            const PawState &s = c.paws[p];
            if (s.key < 0) continue;
            bool there = !s.lifted && framesSince(s.at, now) >= 1;
            paw[p] = 1 + 2 * s.key + there;
            pushed[s.key] = pushed[s.key] || there || s.lifted > 0 || !s.again;
        }

        Vec v{c.aside.at, c.down.at + motion::breath * breath};
        if (c.mood == Mood::YAWNING) v.y -= motion::stretch * std::sin(kPi * smooth(t / float(kYawn)));
        if (c.mood == Mood::DROWSY) v.y += motion::sink * smooth(t / float(kDrowsy));
        Mat body = square * lean(v), face = body * Mat::move(c.gaze);
        if (c.mood != Mood::ASLEEP) {
            bool yawns = c.mood == Mood::YAWNING && t > 0.35f && t < 1.45f, smiles = happy(c) && !c.asleep();
            bool shut = isPrivate || c.mood == Mood::YAWNING || now - c.blinkAt < kBlink;
            part(has[BODY], body, b);
            part(has[smiles ? EYES_JOY : c.mood == Mood::DROWSY ? EYES_SLEEP : shut ? EYES_BLINK : EYES], face, b);
            part(has[smiles || yawns ? MOUTH_JOY : MOUTH], face, b);
        }
        part(library().keyboard, square, NK_HIT_KEYBOARD);
        for (int k = 0; k < KEYS; k++) part(library().keys[k][pushed[k]], square, NK_HIT_KEYBOARD);
        if (c.mood == Mood::ASLEEP) {
            part(has[ASLEEP], square * lean({0, motion::breath * 1.6f * breath}), b);
            return;
        }
        for (int p = 0; p < PAWS; p++) {
            int image = has[PAW + p * ONE_PAW + paw[p]];
            Vec at = library().at[size_t(image)], moved = lean(v) * at;
            // A paw at rest goes along with the body. One on a key stays where the key is.
            part(image, paw[p] == RESTING ? square * Mat::move(moved.x - at.x, moved.y - at.y) : square, b);
        }
    }

    void drawLetter(const Letter &l) {
        float u = float(now - l.born), alpha = 1 - clamp01((u - float(kLetterLife - kLetterFade)) / float(kLetterFade));
        float s = u < 0.1f ? 0.55f + 0.55f * std::sin(u / 0.1f * kPi * 0.62f) : 1;
        Mat m = Mat::move(l.at.x, l.at.y + motion::rise * (0.77f - std::min(u / 0.16f, 1.f))) * Mat::turn(std::atan(motion::slope)) * Mat::scale(s);
        const Image &cap = images[size_t(library().letter)];
        add(library().letter, m * Mat::move(-float(cap.w) / 2, -float(cap.h) / 2), alpha, NK_HIT_NONE);
        float wide = 0; // in letter heights; the letters of East Asia are wider
        for (const char *c = l.shows; *c; c++) wide += (*c & 0xC0) == 0x80 ? 0 : *c & 0x80 ? 1 : 0.68f;
        m = m * Mat::move(0, -float(cap.h) * 0.045f);
        sprites.push_back({NK_TEXT, m.a, m.b, m.c, m.d, m.tx, m.ty, alpha, l.shows, float(cap.w) * std::min(0.55f, 0.76f / wide), 0x342248});
        owner.push_back(NK_HIT_NONE);
    }

    void draw() {
        sprites.clear();
        owner.clear();
        for (int b = 0; b < NK_BREEDS; b++)
            if (cats[size_t(b)].on) drawCat(b);
        for (const Letter &l : letters) drawLetter(l);
        for (const Particle &p : fx) {
            float t = float(now - p.at);
            const Image &im = images[size_t(p.image)];
            float s = p.size / float(std::max(1, std::max(im.w, im.h))) * mix(0.5f, 1, easeOut(t / 0.18f));
            add(p.image, Mat::move(p.x, p.y - kFxRise * easeOut(t / 1.1f)) * Mat::scale(s) * Mat::move(-float(im.w) / 2, -float(im.h) / 2),
                1 - clamp01((t - 0.4f) / 1.1f), NK_HIT_NONE);
        }
    }
};

struct NkScript {
    enum Kind { DOWN, UP, CLICK, LOOK, PET, PRIVATE, PUBLIC };
    struct Event { double at; Kind kind; int what; char shows[8]; Vec where; };
    std::vector<Event> events;
    size_t next = 0;

    void add(double at, Kind kind, int what = 0, const char *shows = "", Vec where = {0, 0}) {
        Event e{at, kind, what, {}, where};
        std::snprintf(e.shows, sizeof e.shows, "%s", shows);
        events.push_back(e);
    }
    void type(double from, double rate, const std::string &text) {
        for (size_t i = 0; i < text.size(); i++) {
            double at = from + (double(i) + 0.3 * std::sin(double(i) * 2.1)) / rate; // people do not type like a metronome
            Spot spot = spotForCharacter(text[i]);
            if (spot == NO_SPOT) continue;
            const char letter[] = {char(std::toupper(text[i])), 0};
            add(at, DOWN, catsKeyAt(kColumn[spot]), text[i] == '\n' ? "↵" : text[i] == '\b' ? "⌫" : text[i] == ' ' ? "␣" : letter);
            add(at + std::min(0.07, 0.45 / rate), UP, catsKeyAt(kColumn[spot]));
        }
    }
};

extern "C" {

NekoCore *nk_create(uint32_t seed) { return new NekoCore(seed); }
void nk_destroy(NekoCore *c) { delete c; }

int nk_image_count(void) { return int(library().paths.size()); }
const char *nk_image_path(int i) { return library().paths[size_t(i)].c_str(); }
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
    double l = 1e9, t = 1e9, r = -1e9, b = -1e9;
    for (int i = 0; i < NK_BREEDS; i++) {
        const Cat &cat = c->cats[size_t(i)];
        if (!cat.on) continue;
        for (int image : {library().keyboard, library().cats[i][BODY]}) {
            const Image &im = c->images[size_t(image)];
            Vec at = library().at[size_t(image)];
            l = std::min(l, double(cat.x + at.x));
            r = std::max(r, double(cat.x + at.x) + im.w);
            t = std::min(t, double(motion::squareY + at.y));
            b = std::max(b, double(motion::squareY + at.y) + im.h);
        }
    }
    return {l, t, r - l, b - t};
}

void nk_set_cats(NekoCore *c, int mask) {
    for (int b = 0; b < NK_BREEDS; b++) {
        Cat &cat = c->cats[size_t(b)];
        bool on = mask >> b & 1;
        if (on == cat.on) continue;
        cat = {};
        cat.on = on;
    }
    c->seat();
}
void nk_set_rest_speed(NekoCore *c, double speed) { c->speed = speed; }

void nk_key(NekoCore *c, int key, int down, const char *shows) { c->key(key, down != 0, shows); }
void nk_set_letters(NekoCore *c, int on) { c->setLetters(on != 0); }
void nk_release_keys(NekoCore *c) { c->releaseKeys(); }
void nk_set_private(NekoCore *c, int on) { c->setPrivate(on != 0); }

void nk_pointer(NekoCore *c, double x, double y) {
    c->pointer = {float(x), float(y)};
    c->pointerKnown = true;
}
void nk_click(NekoCore *c) { c->clicks++; }

int nk_tick(NekoCore *c, double now) { return c->tick(now); }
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
        if (cat.on && cat.asleep() && c->now < cat.purrUntil) return 1;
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
    nk_set_cats(c, 7);
    c->now = 100;
    for (Cat &cat : c->cats) cat.happyUntil = 1000;
    c->cats[NK_RUSSIAN].paws[LEFT] = {0, false, c->now - 0.05, 0}; // caught in the middle of a press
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
        } else if (kind == "click") {
            s->add(from, NkScript::CLICK);
        } else if (kind == "look") {
            Vec where{0, 0};
            f >> where.x >> where.y;
            s->add(from, NkScript::LOOK, 0, "", where);
        } else if (kind == "private") {
            f >> to;
            s->add(from, NkScript::PRIVATE);
            s->add(to, NkScript::PUBLIC);
        } else if (kind == "pet") {
            f >> words;
            for (int b = 0; b < NK_BREEDS; b++)
                if (words == kBreed[b]) s->add(from, NkScript::PET, b);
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
        case NkScript::CLICK: nk_click(c); break;
        case NkScript::LOOK: nk_pointer(c, e.where.x, e.where.y); break;
        case NkScript::PET: c->pet(e.what); break;
        case NkScript::PRIVATE: c->setPrivate(true); break;
        case NkScript::PUBLIC: c->setPrivate(false); break;
        }
    }
}

} // extern "C"
