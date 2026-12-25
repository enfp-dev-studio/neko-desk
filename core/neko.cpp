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
struct Placed { const char *picture; Vec at; };           // where its top left corner goes on a cat's own square
struct CatsKey { float upTo; Vec letter; };               // `upTo`: see column in keys.h; where its letter pops up
struct Eyes { float x, y, apart; };                       // of a picture: the middle between them, and how far apart they are

enum Paw { LEFT, RIGHT, PAWS };

#include "motion_data.h"

constexpr const char *kBreed[NK_BREEDS] = {"cheese", "russian", "ragdoll"};
constexpr float kPi = 3.14159265f;
constexpr double kFrame = 1 / 60.;
constexpr int KEYS = NK_KEYS;
static_assert(sizeof motion::keys / sizeof *motion::keys == KEYS, "motion.json and neko.h disagree about the keys");

// ── Pictures ── every piece is cut out of a square that is the same for all of them, so laying one over another just fits
enum Pose { SIT, LIE, POSES, ASLEEP = POSES };            // asleep is a single picture, as are the two between sitting and lying
enum Part { BODY, EYES, EYES_BLINK, EYES_JOY, MOUTH, MOUTH_JOY, REST, UP = REST + PAWS, DOWN = UP + KEYS, PARTS = DOWN + KEYS };
enum Look { SITTING, BETWEEN_1, BETWEEN_2, LYING, SLEEPING, LOOKS }; // from the highest head to the lowest

struct Library {
    std::vector<std::string> paths;
    std::vector<Vec> at;
    int cats[NK_BREEDS][POSES][PARTS], whole[NK_BREEDS][LOOKS], shadow, keyboard, keys[KEYS][2], letter, heart, sparkle;

    int add(const std::string &name) {
        Vec place{0, 0};
        for (const Placed &p : motion::places)
            if (name == p.picture) place = p.at;
        paths.push_back(name + ".png");
        at.push_back(place);
        return int(paths.size()) - 1;
    }
    Library() {
        static constexpr const char *parts[REST] = {"body", "eyes_open", "eyes_blink", "eyes_joy", "mouth", "mouth_joy"};
        static constexpr const char *sides[] = {"left_", "right_"};
        for (int b = 0; b < NK_BREEDS; b++) {
            std::string cat = std::string("scene/") + kBreed[b] + "/";
            for (int pose : {SIT, LIE}) {
                std::string dir = cat + (pose == SIT ? "sit/" : "lie/");
                int *of = cats[b][pose];
                for (int i = 0; i < REST; i++) of[i] = add(dir + parts[i]);
                for (int p = 0; p < PAWS; p++) of[REST + p] = add(dir + sides[p] + "rest");
                for (int k = 0; k < KEYS; k++) {
                    std::string paw = dir + sides[motion::paws[k]], key = std::to_string(k + 1);
                    of[UP + k] = add(paw + "up" + key);
                    of[DOWN + k] = add(paw + "down" + key);
                }
            }
            whole[b][SITTING] = whole[b][LYING] = -1; // put together from pieces
            whole[b][BETWEEN_1] = add(cat + "down1");
            whole[b][BETWEEN_2] = add(cat + "down2");
            whole[b][SLEEPING] = add(cat + "asleep");
        }
        shadow = add("scene/keyboard/shadow");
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

/// How a whole cat gives way: its head moves, its paws and the keyboard stay, and everything between follows.
struct Bend {
    float x, y;           // how far the head goes
    float wider, around;  // and how much wider it gets, on both sides of `around`
    float still;          // from this row down nothing moves; above motion::whole everything does
    float share(float row) const { return smooth((still - row) / (still - motion::whole)); } // that a row takes of it
};

// One of the cats' keys, from a press until the paw is off it again.
struct Press {
    enum Hand { WAITS, THERE, GONE };
    bool on = false, again = false; // again: it was down already and has to come up first
    double at = -10, lifted = 0;    // when it went down; when it came up, 0 before that
    int least = 0;                  // frames it stays down
    Hand hand = WAITS;              // the paw's; none comes while the cat sits up or lies down
    bool left = false;              // the paw went on to another key
    bool felt = false;              // by the body
};
enum class Mood { AWAKE, YAWNING, DROWSY, ASLEEP };

struct Cat {
    bool on = true;
    float x = 0;     // of the left edge of its square
    int rank = 0;    // among those that are here, from the left
    Press keys[KEYS];
    int paws[PAWS] = {-1, -1}; // the key each is at, or -1
    struct Coming { double at; int key; }; // presses on their way to this cat: each one is a frame later than its neighbour
    std::deque<Coming> coming;
    int pose = SIT;                          // where it is, or is going
    float from = 0, height = 0;              // 0 sitting, 1 lying, 2 asleep: when it set out, and now
    double turned = -10, takes = 0.1;        // when it set out, and for how long
    double landAt = 0;
    float landing = 0;
    Swing down, aside, land;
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
    char shows[16] = {}; // UTF-8; gone together with its keycap
    Vec at{0, 0};
    double born = -10;
    float grows = 1;     // from this size
};
struct Particle { int image; Vec at; float size; double born; };

// Slow typing is done sitting, fast typing lying down. The two speeds are apart, so that nobody goes back and forth.
constexpr double kLately = 1.2, kFast = 4, kSlow = 2, kCalm = 0.9; // presses a second over so long; slow for so long
constexpr double kLieDown = 0.3, kSitUp = 0.5, kWakeUp = 0.4, kDoze = 1.7, kChinDown = 0.4;
constexpr double kPawsFrom = 0.2;                // of lying down or sitting up: a press from then on gets a paw at the end
constexpr int kApart = 3;                        // frames from one cat's change to the next one's
constexpr int kPressed[POSES] = {9, 7}, kLeaving[POSES] = {4, 3}; // frames a key stays down at least, and a paw takes to leave
constexpr int kPassed = 2;                       // frames it stays down when its paw goes on to another key
constexpr int kClick = NK_KEY_NONE;
constexpr double kBlink = 0.1;
constexpr double kRestAfter = 20;                // yawns begin
constexpr double kSleepAfter[NK_BREEDS] = {240, 360, 120};
constexpr double kYawn = 1.9;
constexpr double kLetterLife = 0.62, kLetterFade = 0.22;
constexpr float kFxPx = 80, kFxRise = 80, kFxSmaller = 0.65f; // the one on the left is smaller, and comes a little later
constexpr double kFxLife = 1.5, kFxLater = 0.12;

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
    std::array<Letter, KEYS> letters; // one at a time over each key
    std::vector<NkSprite> sprites;
    std::vector<int> owner; // per sprite: breed, keyboard or none
    std::deque<int> sounds;
    std::deque<double> recent; // presses in the last five seconds
    double now = 0, idle = 0, speed = 1, nextYawn = 0;
    double lastDown = -10, streakFrom = 0, nextSparkle = 0;
    int wanted = SIT;                 // how the awake ones type at this speed
    double wantedAt = -10, slowFrom = -1;
    int lately = 0;                   // presses in the last kLately seconds
    struct Pressed { int key; char shows[16]; };
    std::vector<Pressed> pressed;     // since the last tick
    int clicks = 0;                   // since the last tick
    bool showLetters = true;
    std::array<int, KEYS> held{};     // real keys that are down, for each of the cats' keys
    Vec pointer{0, 0};
    bool pointerKnown = false;
    bool started = false, isPrivate = false;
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
    float stretched(const Cat &c) const { // by a yawn
        return c.mood == Mood::YAWNING ? motion::stretch * std::sin(kPi * smooth(float((now - c.since) / kYawn))) : 0;
    }
    void feel(Cat &c, Mood mood) {
        c.land.at -= stretched(c); // when something comes in between, what is left of it dies away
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
        turn(c, SIT, kWakeUp);
    }

    // ── Sitting, lying down, sitting up again ──
    bool settled(const Cat &c) const { return now - c.turned >= c.takes; }
    void turn(Cat &c, int pose, double takes) {
        if (c.pose == pose) return;
        c.pose = pose;
        c.from = c.height;
        c.turned = now;
        c.takes = takes;
        c.landAt = pose == ASLEEP ? 0 : now + takes * 0.82;
        c.landing = pose == LIE ? 1 : -0.6f;
        for (int &paw : c.paws) paw = -1;
        for (Press &p : c.keys)
            if (p.hand == Press::THERE) p.hand = Press::WAITS;
    }
    /// What this speed is typed like.
    void judge() {
        if (wanted == SIT) {
            if (lately < kFast * kLately) return;
            wanted = LIE;
            wantedAt = now;
            slowFrom = -1;
        } else if (lately >= kSlow * kLately) {
            slowFrom = -1;
        } else if (slowFrom < 0) {
            slowFrom = now;
        } else if (now - slowFrom > kCalm) {
            wanted = SIT;
            wantedAt = now;
        }
    }
    void change(Cat &c, int breed) {
        if (c.wakeAt > 0 && now >= c.wakeAt) wake(c);
        if (c.mood == Mood::YAWNING && now - c.since >= kYawn) sitUp(c);
        if (!c.asleep() && !isPrivate && idle >= kSleepAfter[breed]) {
            feel(c, Mood::DROWSY);
            c.purrUntil = now + 25;
            turn(c, LIE, kSitUp);
        }
        if (c.mood == Mood::DROWSY && c.pose == LIE && now - c.since > kDoze) turn(c, ASLEEP, kChinDown); // the eyes are shut already
        if (c.mood == Mood::DROWSY && c.pose == ASLEEP && settled(c)) feel(c, Mood::ASLEEP);
        if (!c.asleep() && c.pose != wanted && now >= wantedAt + c.rank * kApart * kFrame) turn(c, wanted, wanted == LIE ? kLieDown : kSitUp);
        c.height = mix(c.from, float(c.pose), smooth(float((now - c.turned) / c.takes)));
        if (c.landAt > 0 && now >= c.landAt) {
            c.land.knock(c.landing, motion::land);
            c.landAt = 0;
        }
    }

    // ── Keys and paws ──
    int posture(const Cat &c) const { return c.pose == SIT ? SIT : LIE; }
    bool isDown(const Press &p) const { return p.on && !p.lifted && !(p.again && framesSince(p.at, now) < 1); }
    void press(Cat &c, int key) {
        Press &p = c.keys[key];
        bool again = isDown(p);
        p = {};
        p.on = true;
        p.again = again;
        p.at = now;
        p.least = kPressed[posture(c)];
    }
    /// The paw at this key goes elsewhere.
    void leave(Cat &c, int key) {
        for (int &paw : c.paws)
            if (paw == key) paw = -1;
        c.keys[key].hand = Press::GONE;
        c.keys[key].left = true;
        c.keys[key].least = kPassed;
    }
    void reach(Cat &c, int key) {
        int &paw = c.paws[motion::paws[key]];
        if (paw >= 0 && paw != key) leave(c, paw);
        paw = key;
        c.keys[key].hand = Press::THERE;
    }
    void moveKeys(Cat &c) {
        for (; !c.coming.empty() && c.coming.front().at <= now + kFrame / 4; c.coming.pop_front()) {
            int key = c.coming.front().key;
            press(c, key != kClick ? key : c.pose == SIT ? KEYS / 2 : KEYS - 1);
        }
        for (int n = 0; n < KEYS && settled(c) && c.pose != ASLEEP; n++) { // the last press has the last word about where a paw is
            int next = -1;
            for (int key = 0; key < KEYS; key++) {
                const Press &p = c.keys[key];
                if (p.on && p.hand == Press::WAITS && (next < 0 || p.at < c.keys[next].at)) next = key;
            }
            if (next < 0) break;
            if (c.keys[next].at >= c.turned + kPawsFrom || held[size_t(next)]) reach(c, next);
            else c.keys[next].hand = Press::GONE;
        }
        for (int key = 0; key < KEYS; key++) {
            Press &p = c.keys[key];
            if (!p.on) continue;
            if (!p.felt && framesSince(p.at, now) >= 1) {
                p.felt = true;
                c.down.knock(1, motion::down);
                c.aside.knock(KEYS > 1 ? 2.f * float(key) / (KEYS - 1) - 1 : 0, motion::aside);
            }
            if (!p.lifted && framesSince(p.at, now) > p.least && (p.left || !held[size_t(key)])) p.lifted = now;
            if (p.lifted && framesSince(p.lifted, now) >= kLeaving[posture(c)]) {
                for (int &paw : c.paws)
                    if (paw == key) paw = -1;
                p = {};
            }
        }
    }

    // ── What the person does ──
    void key(int k, bool down, const char *shows) {
        if (isPrivate || k < 0 || k >= KEYS) return;
        held[size_t(k)] = std::max(0, held[size_t(k)] + (down ? 1 : -1));
        if (!down) return;
        Pressed p{k, {}};
        if (shows) std::snprintf(p.shows, sizeof p.shows, "%s", shows);
        pressed.push_back(p);
    }
    void releaseKeys() { held.fill(0); }
    void forgetPressed() {
        std::fill(pressed.begin(), pressed.end(), Pressed{}); // what they show, too
        pressed.clear();
    }
    void setPrivate(bool on) {
        if (on == isPrivate) return;
        isPrivate = on;
        forgetPressed();
        letters.fill({});
        releaseKeys();
        for (Cat &c : cats) {
            c.coming.clear();
            if (c.mood == Mood::YAWNING) sitUp(c);
        }
        draw(); // nothing may still point at the letters
    }
    void setLetters(bool on) {
        showLetters = on;
        if (!on) letters.fill({});
        draw();
    }

    void typed() {
        count += int64_t(pressed.size());
        idle = 0;
        nextYawn = kRestAfter;
        if (now - lastDown > 1) streakFrom = now;
        lastDown = now;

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
                if (!c.on) continue;
                if (c.mood == Mood::YAWNING) sitUp(c);
                c.coming.push_back({now + c.rank * kFrame, p.key});
            }
        }
        forgetPressed();
    }
    void clicked() {
        if (!isPrivate) {
            idle = 0;
            nextYawn = kRestAfter;
            for (Cat &c : cats)
                if (c.on && !c.asleep()) sitUp(c), c.coming.push_back({now + c.rank * kFrame, kClick});
        }
        clicks = 0;
    }
    void popUp(const Pressed &p) {
        int n = 0;
        for (Cat &c : cats) n += c.on;
        Vec at = motion::keys[p.key].letter;
        Letter &l = letters[size_t(p.key)];
        l = {{}, {0, motion::squareY + at.y}, now, now - l.born < kLetterLife ? 0.85f : 0.55f};
        for (Cat &c : cats)
            if (c.on && c.rank == (n - 1) / 2) l.at.x = c.x + at.x; // in front of the one in the middle
        std::snprintf(l.shows, sizeof l.shows, "%s", p.shows);
    }

    // ── Petting and effects ──
    /// One beside each ear, where they rise past nothing of the cat.
    void sparkle(int image, int b) {
        const Cat &c = cats[size_t(b)];
        const auto &places = motion::sparks[b][c.height > 1];
        for (int side : {LEFT, RIGHT}) {
            Vec a = places[0][side], z = places[1][side];
            float k = c.height > 1 ? c.height - 1 : c.height;
            fx.push_back({image, {c.x + mix(a.x, z.x, k), motion::squareY + mix(a.y, z.y, k)}, kFxPx * (side == LEFT ? kFxSmaller : 1), now + (side == LEFT ? kFxLater : 0)});
        }
    }
    void pet(int b) {
        Cat &c = cats[size_t(b)];
        if (!c.on) return;
        c.petAt = now;
        c.happyUntil = now + 1.8;
        sparkle(library().heart, b);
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
    /// Where each picture has its eyes, as a height between sitting (0), lying (1) and asleep (2).
    static std::array<float, LOOKS> heights(int b) {
        const auto &eyes = motion::eyes[b];
        std::array<float, LOOKS> all{};
        for (int i = 0; i < SLEEPING; i++) all[size_t(i)] = (eyes[i].y - eyes[SITTING].y) / (eyes[LYING].y - eyes[SITTING].y);
        all[SLEEPING] = 2;
        return all;
    }
    static Eyes eyesAt(int b, float height) {
        auto all = heights(b);
        size_t i = 1;
        while (i < SLEEPING && height > all[i]) i++;
        const Eyes &a = motion::eyes[b][i - 1], &z = motion::eyes[b][i];
        float k = clamp01((height - all[i - 1]) / (all[i] - all[i - 1]));
        return {mix(a.x, z.x, k), mix(a.y, z.y, k), mix(a.apart, z.apart, k)};
    }
    bool happy(const Cat &c) const {
        if (isPrivate) return false;
        return now < c.happyUntil || (c.pose == LIE && !c.asleep() && now - c.turned > 0.9 && now - lastDown < 1);
    }
    /// How far the face turns towards the pointer.
    Vec lookAt(int b) const {
        const Cat &c = cats[size_t(b)];
        if (!pointerKnown || isPrivate || c.mood != Mood::AWAKE || !settled(c) || happy(c)) return {0, 0};
        Eyes eyes = eyesAt(b, c.height);
        float dx = pointer.x - c.x - eyes.x, dy = pointer.y - motion::squareY - eyes.y;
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
        while (!recent.empty() && now - recent.front() > 5) recent.pop_front();
        lately = 0;
        for (double at : recent) lately += now - at < kLately;
        if (!isPrivate) judge();

        bool moving = false;
        for (int b = 0; b < NK_BREEDS; b++) {
            Cat &c = cats[size_t(b)];
            c.rub = std::max(0.f, c.rub - float(dt) * 120);
            if (!c.on) continue;
            change(c, b);
            moveKeys(c);
            c.down.step(float(dt), motion::down);
            c.aside.step(float(dt), motion::aside);
            c.land.step(float(dt), motion::land);
            Vec want = lookAt(b);
            float k = 1 - std::exp(-12 * float(dt));
            c.gaze = {mix(c.gaze.x, want.x, k), mix(c.gaze.y, want.y, k)};
            if (now >= c.nextBlink) {
                c.blinkAt = now;
                c.nextBlink = now + random(2.5f, 6);
            }
            moving = moving || c.down.moving() || c.aside.moving() || c.land.moving() || !settled(c) || !c.coming.empty() || c.wakeAt > 0 ||
                     c.mood == Mood::YAWNING || c.mood == Mood::DROWSY || std::hypot(want.x - c.gaze.x, want.y - c.gaze.y) > 0.1f;
            for (int key = 0; key < KEYS; key++) {
                const Press &p = c.keys[key];
                moving = moving || (p.on && (p.lifted || !held[size_t(key)] || now - p.at < 0.2));
            }
        }
        if (!isPrivate && idle >= kRestAfter && idle >= nextYawn) {
            nextYawn = idle + random(9, 20);
            std::vector<Cat *> free;
            for (Cat &c : cats)
                if (c.on && c.mood == Mood::AWAKE) free.push_back(&c);
            if (!free.empty()) feel(*free[size_t(random(0, float(free.size()) - 0.01f))], Mood::YAWNING);
        }

        bool fast = now - lastDown < 1 && now - streakFrom > 5 && recent.size() >= 20;
        if (fast && now >= nextSparkle) {
            for (int b = 0; b < NK_BREEDS; b++)
                if (cats[size_t(b)].on && !cats[size_t(b)].asleep()) sparkle(library().sparkle, b);
            nextSparkle = now + 4;
        }
        bool shows = false;
        for (Letter &l : letters)
            if (now - l.born < kLetterLife) shows = true;
            else l = {};
        fx.erase(std::remove_if(fx.begin(), fx.end(), [&](const Particle &p) { return now - p.born > kFxLife; }), fx.end());

        draw();
        return moving || !fx.empty() || shows ? NK_LIVELY : NK_SLOW;
    }

    // ── Drawing ──
    void add(int image, const Mat &m, float alpha, int who, float from, float to) {
        sprites.push_back({image, m.a, m.b, m.c, m.d, m.tx, m.ty, alpha, from, to, nullptr, 0, 0});
        owner.push_back(who);
    }
    void add(int image, const Mat &m, float alpha, int who) { add(image, m, alpha, who, 0, float(images[size_t(image)].h)); }
    void part(int image, const Mat &square, int who) { add(image, square * Mat::move(library().at[size_t(image)]), 1, who); }

    /// A piece of a cat, cut into rows that each go their own way. Neighbours meet exactly, so no gap shows.
    void bent(int image, const Mat &square, const Bend &bend, int who) {
        const int rows = std::min(48, std::max(8, int(std::fabs(bend.wider) * 700))); // widths go in steps, too small to see
        const Vec at = library().at[size_t(image)];
        const float bottom = at.y + float(images[size_t(image)].h);
        auto edge = [&](int i) { return mix(motion::whole, bend.still, float(i) / float(rows)); };
        for (int i = -1; i <= rows; i++) {                 // on the screen the cuts are always at the same heights
            float y0 = edge(std::max(i, 0)), y1 = edge(std::min(i + 1, rows)), w0 = bend.share(y0), w1 = bend.share(y1);
            float p0 = y0 - w0 * bend.y, p1 = y1 - w1 * bend.y; // the same heights in the picture
            float from = std::max(at.y, i < 0 ? -1e6f : p0), to = std::min(bottom, i == rows ? 1e6f : p1);
            if (from >= to) continue;
            float tall = i < 0 || i == rows ? 1 : (y1 - y0) / (p1 - p0), more = i < 0 || i == rows ? 0 : (w1 - w0) / (p1 - p0);
            float wide = 1 / (1 - (w0 + w1) / 2 * bend.wider), side = (w0 - more * p0) * bend.x + bend.around * (1 - 1 / wide) * -1;
            Mat m{wide, 0, wide * more * bend.x, tall, wide * side, y0 - tall * p0};
            add(image, square * m * Mat::move(at), 1, who, from - at.y, to - at.y);
        }
    }

    void drawCat(int b) {
        const Cat &c = cats[size_t(b)];
        const Mat square = Mat::move(c.x, motion::squareY);
        part(library().shadow, square, NK_HIT_NONE);
        part(library().keyboard, square, NK_HIT_KEYBOARD);
        for (int k = 0; k < KEYS; k++) part(library().keys[k][isDown(c.keys[k])], square, NK_HIT_KEYBOARD);

        // The picture that is nearest to where the head is, moved the rest of the way. Those between have open eyes: not at a password.
        auto all = heights(b);
        int look = SITTING;
        for (int i = 1; i < LOOKS; i++)
            if (!(isPrivate && i < LYING) && std::fabs(all[size_t(i)] - c.height) < std::fabs(all[size_t(look)] - c.height)) look = i;
        const Eyes &are = motion::eyes[b][look];
        Eyes want = eyesAt(b, c.height);
        float t = float(now - c.since), breath = std::sin(float(std::fmod(now, 2 * kPi / 2.2)) * 2.2f);
        Bend bend{0, 0, 0, want.x, look == SLEEPING ? motion::asleep : c.height > 1 ? motion::dozing : motion::still};
        float full = bend.share(want.y); // so that the eyes get all of it
        bend.x = (want.x - are.x) / full + c.aside.at;
        bend.y = (want.y - are.y) / full + c.down.at + c.land.at;
        bend.wider = (1 - are.apart / want.apart) / full;
        bend.y += motion::breath * breath * (c.mood == Mood::ASLEEP ? 1.6f : 1) - stretched(c);
        if (library().whole[b][look] >= 0) return bent(library().whole[b][look], square, bend, b);

        int pose = look == SITTING ? SIT : LIE;
        const int *has = library().cats[b][pose];
        Mat face = square * Mat::move(c.gaze);
        bool yawns = c.mood == Mood::YAWNING && t > 0.35f && t < 1.45f, smiles = happy(c) && !c.asleep();
        bool shut = isPrivate || c.asleep() || c.mood == Mood::YAWNING || now - c.blinkAt < kBlink;
        bent(has[BODY], square, bend, b);
        bent(has[smiles ? EYES_JOY : shut ? EYES_BLINK : EYES], face, bend, b);
        bent(has[smiles || yawns ? MOUTH_JOY : MOUTH], face, bend, b);
        for (int p = 0; p < PAWS; p++) {
            int key = c.paws[p];
            bool there = key >= 0 && !c.keys[key].lifted && framesSince(c.keys[key].at, now) >= 1;
            bent(has[key < 0 ? REST + p : (there ? DOWN : UP) + key], square, bend, b);
        }
    }

    void drawLetter(const Letter &l) {
        float u = float(now - l.born), alpha = 1 - clamp01((u - float(kLetterLife - kLetterFade)) / float(kLetterFade));
        float s = u < 0.1f ? l.grows + (1.1f - l.grows) * std::sin(u / 0.1f * kPi * 0.62f) : 1;
        Mat m = Mat::move(l.at.x, l.at.y + motion::rise * (0.71f - std::min(u / 0.16f, 1.f))) * Mat::turn(motion::tilt) * Mat::scale(s);
        const Image &cap = images[size_t(library().letter)];
        add(library().letter, m * Mat::move(-float(cap.w) / 2, -float(cap.h) / 2), alpha, NK_HIT_NONE);
        float wide = 0; // in letter heights; the letters of East Asia are wider
        for (const char *c = l.shows; *c; c++) wide += (*c & 0xC0) == 0x80 ? 0 : *c & 0x80 ? 1 : 0.68f;
        m = m * Mat::move(0, -float(cap.h) * 0.045f);
        sprites.push_back({NK_TEXT, m.a, m.b, m.c, m.d, m.tx, m.ty, alpha, 0, 0, l.shows, float(cap.w) * std::min(0.55f, 0.76f / wide), 0x342248});
        owner.push_back(NK_HIT_NONE);
    }

    void draw() {
        sprites.clear();
        owner.clear();
        for (int b = 0; b < NK_BREEDS; b++)
            if (cats[size_t(b)].on) drawCat(b);
        for (const Letter &l : letters)
            if (now - l.born < kLetterLife) drawLetter(l);
        for (const Particle &p : fx) {
            float t = float(now - p.born);
            if (t < 0) continue;
            const Image &im = images[size_t(p.image)];
            float s = p.size / float(std::max(1, std::max(im.w, im.h))) * mix(0.5f, 1, easeOut(t / 0.18f));
            add(p.image, Mat::move(p.at.x, p.at.y - kFxRise * easeOut(t / 1.1f)) * Mat::scale(s) * Mat::move(-float(im.w) / 2, -float(im.h) / 2),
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

void nk_image_size(const NekoCore *c, int i, int *w, int *h) {
    *w = c->images[size_t(i)].w;
    *h = c->images[size_t(i)].h;
}

double nk_scene_width(void) { return motion::sceneW; }
double nk_scene_height(void) { return motion::sceneH; }
double nk_points_per_px(void) { return motion::ptPerPx; }

NkRect nk_content(const NekoCore *c) {
    double l = 1e9, t = 1e9, r = -1e9, b = -1e9;
    for (int i = 0; i < NK_BREEDS; i++) {
        const Cat &cat = c->cats[size_t(i)];
        if (!cat.on) continue;
        for (int image : {library().keyboard, library().cats[i][SIT][BODY], library().cats[i][LIE][BODY]}) {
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
        if (u < 0 || v < s.from || u >= im.w || v >= s.to) continue;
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
    c->press(c->cats[NK_RUSSIAN], 0); // caught in the middle of a press
    c->reach(c->cats[NK_RUSSIAN], 0);
    c->now += 0.05;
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
