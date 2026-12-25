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
enum Pose { SIT, LIE, POSES };
enum Paw { LEFT, RIGHT, PAWS };
struct CatsKey {
    float upTo;        // see column in keys.h
    int paw;           // that presses it
    Vec press;         // how far it goes, and which way
    Vec foot;          // where the sole is that rests on it
    Vec lean;          // how far the cat leans to reach it, sitting,
    Vec shoulder;      // and how far the shoulder of that paw goes along
    Vec letter;        // where its letter pops up
};
enum Layer {
    BASE, KEY1, KEY2, KEY3, FRONT, BODY, HEAD, CHIN, EYES, MOUTH,
    LEFT_ARM_LINE, LEFT_PAW_LINE, LEFT_ARM, LEFT_PAW, RIGHT_ARM_LINE, RIGHT_PAW_LINE, RIGHT_ARM, RIGHT_PAW, LAYERS
};
struct Posture {
    Vec lift;          // how far a paw swings up
    bool turns;        // the arms, about the shoulders; otherwise they only go along with the paws
    Layer order[LAYERS + 1]; // from the back to the front, up to LAYERS
};
struct Look {
    Vec eyes;          // the middle between them
    Vec arms[PAWS];    // the shoulders, or, when the arms do not turn, how far they stretch from the ankles
    Vec sparks[PAWS];  // beside the ears, where hearts and sparkles begin
};
struct Breed {
    Look looks[POSES];
    Vec meet;          // where the eyes are when one set of pictures gives way to the other
    float follows[PAWS]; // how much of the body's way to the side the shoulders go too
};

#include "motion_data.h"

constexpr const char *kBreed[NK_BREEDS] = {"cheese", "russian", "ragdoll"};
constexpr float kPi = 3.14159265f;
constexpr double kFrame = 1 / 60.;
constexpr int KEYS = NK_KEYS;
static_assert(sizeof motion::keys / sizeof *motion::keys == KEYS && FRONT - KEY1 == KEYS, "motion.json and neko.h disagree about the keys");

// ── Pictures ── every piece is cut out of a square that is the same for all of them, so laying one over another just fits
enum Eyes { OPEN, BLINK, JOY, LOOKS };

struct Library {
    std::vector<std::string> paths;
    std::vector<Vec> at;
    int layers[NK_BREEDS][POSES][LAYERS], eyes[NK_BREEDS][POSES][LOOKS], smile[NK_BREEDS][POSES], shadow, letter, heart, sparkle;

    int add(const std::string &name) {
        Vec place{0, 0};
        for (const Placed &p : motion::places)
            if (name == p.picture) place = p.at;
        paths.push_back(name + ".png");
        at.push_back(place);
        return int(paths.size()) - 1;
    }
    Library() {
        static constexpr const char *names[LAYERS] = {"base", "key1", "key2", "key3", "front", "body", "head", "chin", "eyes_open", "mouth"};
        static constexpr const char *limbs[] = {"arm_line", "paw_line", "arm", "paw"}; // the same for all four
        shadow = add("scene/keyboard/shadow");
        int keyboard[BODY], limb[NK_BREEDS][4];
        for (int i = BASE; i < BODY; i++) keyboard[i] = add(std::string("scene/keyboard/") + names[i]);
        for (int b = 0; b < NK_BREEDS; b++)
            for (int i = 0; i < 4; i++) limb[b][i] = add(std::string("scene/") + kBreed[b] + "/" + limbs[i]);
        for (int b = 0; b < NK_BREEDS; b++)
            for (int pose : {SIT, LIE}) {
                std::string dir = std::string("scene/") + kBreed[b] + (pose == SIT ? "/sit/" : "/lie/");
                for (const Layer *l = motion::postures[pose].order; *l != LAYERS; l++)
                    layers[b][pose][*l] = *l < BODY ? keyboard[*l] : *l >= LEFT_ARM_LINE ? limb[b][(*l - LEFT_ARM_LINE) % 4] : add(dir + names[*l]);
                eyes[b][pose][OPEN] = layers[b][pose][EYES];
                eyes[b][pose][BLINK] = add(dir + "eyes_blink");
                eyes[b][pose][JOY] = add(dir + "eyes_joy");
                smile[b][pose] = add(dir + "mouth_joy");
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
    static Mat scale(float x, float y, Vec around) { return {x, 0, 0, y, around.x * (1 - x), around.y * (1 - y)}; }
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
Vec mix(Vec a, Vec b, float k) { return {mix(a.x, b.x, k), mix(a.y, b.y, k)}; }
Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y}; }
Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y}; }
Vec operator*(Vec a, float k) { return {a.x * k, a.y * k}; }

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

/// One of the front legs. It strikes a key in the very picture after a press, and swings up afterwards.
struct Leg {
    int from, key;                 // it goes from one key to the other,
    float along = 1;               // so far
    float high = 0;                // 1 is up in the air, 0 rests on the key, -1 has pushed it all the way down
    std::deque<int> next;          // keys it still has to press
    double began = -10, lifted = -10; // the press; when it was over, 0 before that
    float start = 0;               // how high it was then
    bool again = false;            // the key was down already and has to come up first
    explicit Leg(int key) : from(key), key(key) {}
};
enum class Mood { AWAKE, YAWNING, DROWSY, ASLEEP };

struct Cat {
    bool on = true;
    Vec at{0, 0};    // of the top left corner of its square
    int place = 0;   // among those that are here, from the left
    int rank = 0;    // among them, in the order of their answers
    Leg legs[PAWS] = {Leg(0), Leg(KEYS - 1)};
    float depths[KEYS] = {}; // of its keys, 1 is all the way down
    struct Coming { double at; int key; }; // presses on their way to this cat: each one is a frame later than its neighbour
    std::deque<Coming> coming;
    int pose = SIT;                          // where it is, or is going
    float from = 0, way = 0;                 // in frames, 0 sitting, kWay lying: when it set out, and now
    double turned = -10;                     // when it set out
    float pushed = 0;                        // by the keys, as far down as the deepest
    Vec lean{0, 0};
    float nod = 0;                           // 1: its chin is down, asleep
    Swing bob;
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
constexpr double kDoze = 1.7, kChinDown = 0.4;   // from lying down to letting the chin down, and how long that takes
constexpr float kCrouch = 5, kWay = 14;          // frames of lying down: as many of them with the pictures of sitting, and all
constexpr int kApart = 3;                        // frames from one cat's change to the next one's
constexpr float kPressed[POSES] = {9, 5};        // frames a key stays down at least,
constexpr float kRise[POSES] = {5, 3}, kFall[POSES] = {9, 8};  // and then the paw swings up and comes to rest on the key
constexpr size_t kWaiting = 3;                   // presses one leg may be behind
constexpr int kClick = NK_KEY_NONE;
constexpr double kBlink = 0.1;
constexpr double kRestAfter = 20;                // yawns begin
constexpr double kSleepAfter[NK_BREEDS] = {240, 360, 120};
constexpr double kYawn = 1.9;
constexpr double kLetterLife = 0.62, kLetterFade = 0.22;
constexpr float kFxPx = 80, kFxRise = 80, kFxSmaller = 0.65f; // the one on the left is smaller, and comes a little later
constexpr double kFxLife = 1.5, kFxLater = 0.12;

/// 1 in the very picture where something begins.
float picture(double began, double now) { return float((now - began) / kFrame) + 1; }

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

    explicit NekoCore(uint32_t seed) : rng(seed) {
        pressed.reserve(64); // more than fingers can do between two ticks: it stays where it is, and is wiped there
        seat();
    }

    float random(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); }

    void seat() {
        int n = 0, i = 0;
        for (auto &c : cats) n += c.on;
        for (auto &c : cats)
            if (c.on) c.rank = i++;
        i = 0;
        for (int b : motion::fromLeft) {
            Cat &c = cats[size_t(b)];
            if (!c.on) continue;
            c.at = motion::middle + motion::step * (float(i) - float(n - 1) / 2);
            c.place = i++;
        }
    }

    // ── Moods ──
    float stretched(const Cat &c) const { // by a yawn
        return c.mood == Mood::YAWNING ? motion::stretch * std::sin(kPi * smooth(float((now - c.since) / kYawn))) : 0;
    }
    void feel(Cat &c, Mood mood) {
        c.bob.at -= stretched(c); // when something comes in between, what is left of it dies away
        c.mood = mood;
        c.since = now;
    }
    void sitUp(Cat &c) {
        if (c.mood != Mood::AWAKE) feel(c, Mood::AWAKE);
        c.wakeAt = 0;
    }

    // ── Sitting, lying down, sitting up again ──
    bool settled(const Cat &c) const { return c.way == (c.pose == SIT ? 0 : kWay); }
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
    void change(Cat &c, int breed, float dt) {
        if (c.wakeAt > 0 && now >= c.wakeAt) {
            sitUp(c);
            c.purrUntil = now;
            c.bob.knock(c.startled ? -2.6f : -1.2f, motion::bob); // up with a start, or just up
        }
        if (c.mood == Mood::YAWNING && now - c.since >= kYawn) sitUp(c);
        if (!c.asleep() && !isPrivate && idle >= kSleepAfter[breed]) {
            feel(c, Mood::DROWSY);
            c.purrUntil = now + 25;
        }
        if (c.mood == Mood::DROWSY && now - c.since > kDoze) feel(c, Mood::ASLEEP);
        int pose = c.asleep() ? int(LIE) : wanted;
        if (c.pose != pose && (c.asleep() || now >= wantedAt + c.rank * kApart * kFrame)) {
            c.pose = pose;
            c.from = c.way;
            c.turned = now;
        }
        float gone = picture(c.turned, now);
        c.way = c.pose == LIE ? std::min(kWay, c.from + gone) : std::max(0.f, c.from - gone);
        float more = dt / float(kChinDown);
        c.nod = clamp01(c.mood == Mood::ASLEEP ? c.nod + more : c.nod - more);
    }

    // ── Keys and paws ──
    void move(Cat &c, Leg &l) {
        float f = picture(l.began, now), all = l.again ? 3 : 2; // pictures it takes to press a key all the way
        if (!l.next.empty() && f > all + 0.5f) {
            l.from = l.key;
            l.key = l.next.front();
            l.next.pop_front();
            l.again = l.from == l.key && l.high < 0;
            l.start = l.high;
            l.began = now;
            l.lifted = 0;
            f = 1;
            all = l.again ? 3 : 2;
        }
        const float down = -1, first = down * 0.35f; // the key gives way in the first picture
        l.along = l.from == l.key ? 1 : f < 1 ? 0.75f * f : std::min(1.f, 0.75f + 0.25f * (f - 1)); // it slides in on the last bit
        if (!l.lifted && f > std::max(all, kPressed[c.pose]) + 0.5f && !held[size_t(l.key)]) {
            l.lifted = now;
        }
        if (l.lifted) {
            float up = picture(l.lifted, now), rise = kRise[c.pose];
            l.high = up < rise ? mix(down, 1, easeOut(up / rise)) : 1 - smooth((up - rise) / kFall[c.pose]);
        } else {
            float g = f - (all - 2);
            l.high = g < 0 ? mix(l.start, 0.1f, f) : g < 1 ? mix(l.again ? 0.1f : l.start, first, g) : mix(first, down, std::min(1.f, g - 1));
        }
    }
    bool rests(const Cat &c, const Leg &l) const {
        if (!l.next.empty()) return false;
        return l.lifted ? picture(l.lifted, now) >= kRise[c.pose] + kFall[c.pose] : picture(l.began, now) > kPressed[c.pose] + 1 && held[size_t(l.key)];
    }
    void moveKeys(Cat &c, float dt) {
        for (; !c.coming.empty() && c.coming.front().at <= now + kFrame / 4; c.coming.pop_front()) {
            int key = c.coming.front().key;
            if (key == kClick) key = c.legs[RIGHT].key; // wherever that paw is
            auto &next = c.legs[motion::keys[key].paw].next;
            next.push_back(key);
            if (next.size() > kWaiting) next.pop_front();
        }
        for (float &d : c.depths) d = std::max(0.f, d - dt / float(kFrame) / 2); // up again, once nothing is on it
        float deepest = 0;
        Vec lean{0, 0};
        for (Leg &l : c.legs) {
            move(c, l);
            c.depths[l.key] = std::max(0.f, -l.high);
            if (c.pose == SIT) lean = lean + mix(motion::keys[l.from].lean, motion::keys[l.key].lean, l.along);
        }
        for (float d : c.depths) deepest = std::max(deepest, d);
        const float soon = 1 - std::exp(-42 * dt);
        c.pushed = mix(c.pushed, deepest, soon);
        c.lean = mix(c.lean, lean, soon);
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
            for (Leg &l : c.legs) l.next.clear();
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
        l = {{}, at, now, now - l.born < kLetterLife ? 0.85f : 0.55f};
        for (Cat &c : cats)
            if (c.on && c.place == (n - 1) / 2) l.at = c.at + at; // in front of the one in the middle
        std::snprintf(l.shows, sizeof l.shows, "%s", p.shows);
    }

    // ── Petting and effects ──
    /// One beside each ear, where they rise past nothing of the cat.
    void sparkle(int image, int b) {
        const Cat &c = cats[size_t(b)];
        const Look *looks = motion::cats[b].looks;
        for (int side : {LEFT, RIGHT}) {
            Vec at = c.at + mix(looks[SIT].sparks[side], looks[LIE].sparks[side], c.way / kWay);
            fx.push_back({image, at, kFxPx * (side == LEFT ? kFxSmaller : 1), now + (side == LEFT ? kFxLater : 0)});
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
        c.bob.knock(0.8f, motion::bob);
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

    // ── Where its body and its head are ──
    struct Shape { int pose; Mat body, head; };
    /// Between sitting and lying the body is pressed flat and springs back. The two sets of pictures meet with their eyes near one
    /// place; right at it the cat would stand still for a picture.
    Shape shape(int b) const {
        const Cat &c = cats[size_t(b)];
        const int pose = c.way > kCrouch + 0.5f ? LIE : SIT;
        const Vec eyes = motion::cats[b].looks[pose].eyes, off = motion::cats[b].meet - eyes;
        const float a = pose == SIT ? smooth(c.way / kCrouch) : 0; // of the way there, sitting
        float breath = motion::breath * std::sin(float(std::fmod(now, 2 * kPi / 2.2)) * 2.2f) * (c.mood == Mood::ASLEEP ? 1.6f : 1);
        // The head goes there, the ground stays, and the body leans and gives way in between.
        const Vec to = (pose == SIT ? c.lean * (1 - a) : Vec{0, 0}) + Vec{0, motion::dip * c.pushed + c.bob.at + breath - stretched(c)};
        const float tall = motion::stands.y - motion::neck, nod = smooth(c.nod);
        const Mat head = Mat::move(to + motion::nod * nod);
        const Mat body = Mat{1, 0, -to.x / tall, 1 - to.y / tall, motion::stands.y * to.x / tall, motion::stands.y * to.y / tall};
        if (pose == SIT) {
            return {pose, body * Mat::scale(1 + 0.05f * a, 1 - 0.14f * a, motion::stands), head * Mat::move(off.x * a, off.y * a) * Mat::scale(1 + 0.05f * a, 1 + 0.02f * a, eyes)};
        }
        float u = (c.way - kCrouch) / (kWay - kCrouch), yet = std::pow(std::max(0.f, 1 - u / 0.62f), 1.6f);
        float over = 0.04f * std::sin(kPi * clamp01((u - 0.4f) / 0.6f)); // it springs back a little too far
        return {pose, body * Mat::scale(1 + 0.03f * yet, 1 - 0.08f * yet + over, motion::stands),
                head * Mat::move(off.x * yet, off.y * yet - over * tall * 0.34f) * Mat::scale(1 - 0.05f * yet, 1 - 0.03f * yet, eyes)};
    }
    bool happy(const Cat &c) const {
        if (isPrivate) return false;
        return now < c.happyUntil || (c.pose == LIE && !c.asleep() && now - c.turned > 0.9 && now - lastDown < 1);
    }
    /// How far the face turns towards the pointer.
    Vec lookAt(int b) const {
        const Cat &c = cats[size_t(b)];
        if (!pointerKnown || isPrivate || c.mood != Mood::AWAKE || !settled(c) || happy(c)) return {0, 0};
        Vec eyes = motion::cats[b].looks[c.pose].eyes;
        float dx = pointer.x - c.at.x - eyes.x, dy = pointer.y - c.at.y - eyes.y;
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
            change(c, b, float(dt));
            moveKeys(c, float(dt));
            c.bob.step(float(dt), motion::bob);
            Vec want = lookAt(b);
            float k = 1 - std::exp(-12 * float(dt));
            c.gaze = {mix(c.gaze.x, want.x, k), mix(c.gaze.y, want.y, k)};
            if (now >= c.nextBlink) {
                c.blinkAt = now;
                c.nextBlink = now + random(2.5f, 6);
            }
            moving = moving || c.bob.moving() || !settled(c) || !c.coming.empty() || c.wakeAt > 0 || c.mood == Mood::YAWNING || c.mood == Mood::DROWSY ||
                     (c.nod > 0 && c.nod < 1) || !rests(c, c.legs[LEFT]) || !rests(c, c.legs[RIGHT]) || std::hypot(want.x - c.gaze.x, want.y - c.gaze.y) > 0.1f;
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
    void add(int image, const Mat &m, float alpha, int who) {
        sprites.push_back({image, m.a, m.b, m.c, m.d, m.tx, m.ty, alpha, nullptr, 0, 0});
        owner.push_back(who);
    }
    void part(int image, const Mat &m, int who) { add(image, m * Mat::move(library().at[size_t(image)]), 1, who); }

    void drawCat(int b) {
        const Cat &c = cats[size_t(b)];
        const Library &all = library();
        const Shape is = shape(b);
        const Posture &posture = motion::postures[is.pose];
        const Breed &breed = motion::cats[b];
        const Mat square = Mat::move(c.at), body = square * is.body, head = square * is.head, face = head * Mat::move(c.gaze);
        float t = float(now - c.since);
        bool yawns = c.mood == Mood::YAWNING && t > 0.35f && t < 1.45f, smiles = happy(c) && !c.asleep();
        bool shut = isPrivate || c.asleep() || c.mood == Mood::YAWNING || now - c.blinkAt < kBlink;
        for (const Layer *l = posture.order; *l != LAYERS; l++) {
            int image = all.layers[b][is.pose][*l];
            switch (*l) {
            case KEY1: case KEY2: case KEY3: {
                const CatsKey &key = motion::keys[*l - KEY1];
                part(image, square * Mat::move(key.press * c.depths[*l - KEY1]), NK_HIT_KEYBOARD);
                break;
            }
            case BASE: case FRONT: part(image, square, NK_HIT_KEYBOARD); break;
            case BODY: part(image, body, b); break;
            case LEFT_PAW: case LEFT_PAW_LINE: case RIGHT_PAW: case RIGHT_PAW_LINE: {
                part(image, square * Mat::move(sole(c, c.legs[*l >= RIGHT_ARM_LINE]) - motion::sole), b);
                break;
            }
            case LEFT_ARM: case LEFT_ARM_LINE: case RIGHT_ARM: case RIGHT_ARM_LINE: {
                const int side = *l >= RIGHT_ARM_LINE;
                const Vec ankle = sole(c, c.legs[side]) + motion::ankle, arm = breed.looks[is.pose].arms[side];
                part(image, square * reach(ankle, posture.turns ? shoulder(is.body, arm, c.legs[side], breed.follows[side]) : ankle + arm), b);
                break;
            }
            case HEAD: part(image, head, b); break;
            case CHIN: if (c.way > 1.5f) part(image, head, b); break; // the line of it, on its way down
            case EYES: part(all.eyes[b][is.pose][smiles ? JOY : shut ? BLINK : OPEN], face, b); break;
            case MOUTH: part(smiles || yawns ? all.smile[b][is.pose] : image, face, b); break;
            case LAYERS: break;
            }
        }
    }
    /// Where the middle of a paw's sole is. On its way to the key next to its own it swings out a little.
    static Vec sole(const Cat &c, const Leg &l) {
        const CatsKey &a = motion::keys[l.from], &z = motion::keys[l.key];
        const Vec lift = mix(motion::postures[SIT].lift, motion::postures[LIE].lift, c.way / kWay);
        return mix(a.foot, z.foot, l.along) + motion::swerve * (4 * l.along * (1 - l.along)) + (l.high > 0 ? lift * l.high : z.press * -l.high);
    }
    /// Up and down it goes with the body, but aside only in part, and as far as the paw takes it.
    static Vec shoulder(const Mat &body, Vec at, const Leg &l, float follows) {
        const Vec with = body * at, pulled = mix(motion::keys[l.from].shoulder, motion::keys[l.key].shoulder, l.along);
        return Vec{mix(at.x, with.x, follows), with.y} + pulled;
    }
    /// Turns the picture of an arm so that it goes from the ankle to the shoulder, and makes it as long as that; it is always as thick.
    static Mat reach(Vec ankle, Vec shoulder) {
        const Vec is = motion::shoulder - motion::sole, to = shoulder - ankle; // in the picture it stands upright
        const float all = std::hypot(to.x, to.y), k = all / -is.y;
        return Mat{-to.y / all, to.x / all, -to.x / all * k, -to.y / all * k, ankle.x, ankle.y} * Mat::move(motion::sole * -1);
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
        sprites.push_back({NK_TEXT, m.a, m.b, m.c, m.d, m.tx, m.ty, alpha, l.shows, float(cap.w) * std::min(0.55f, 0.76f / wide), 0x342248});
        owner.push_back(NK_HIT_NONE);
    }

    void draw() {
        sprites.clear();
        owner.clear();
        for (const Cat &c : cats)
            if (c.on) part(library().shadow, Mat::move(c.at), NK_HIT_NONE);
        for (int i = 0; i < NK_BREEDS; i++) { // whoever is further down is in front
            int b = motion::fromLeft[motion::step.y < 0 ? NK_BREEDS - 1 - i : i];
            if (cats[size_t(b)].on) drawCat(b);
        }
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
        for (int image : {library().layers[i][SIT][BASE], library().layers[i][SIT][BODY], library().layers[i][SIT][HEAD], library().layers[i][LIE][BODY], library().layers[i][LIE][HEAD]}) {
            const Image &im = c->images[size_t(image)];
            Vec at = library().at[size_t(image)];
            l = std::min(l, double(cat.at.x + at.x));
            r = std::max(r, double(cat.at.x + at.x) + im.w);
            t = std::min(t, double(cat.at.y + at.y));
            b = std::max(b, double(cat.at.y + at.y) + im.h);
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
    Cat &cat = c->cats[NK_RUSSIAN]; // caught in the middle of a press
    cat.legs[LEFT].high = -(cat.depths[0] = 1);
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
