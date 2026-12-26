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
struct Placed { int picture; Vec at; };          // where its top left corner goes
struct Cel {                                     // a whole cat, this far on its way from sitting, 0, to lying, 1
    float low;
    Placed body, shadow;
    Vec eye;                                     // between its eyes, and how the head is turned
    float turn;
};
struct Cels { int first, count; };               // the same thing done, from sitting to lying
struct Board {                                   // as long as there are cats for
    Vec scene;                                   // how large the picture is with it
    Placed base, shadow;
    float upTo[9];                               // which part of the real keyboard each of its keys is for, see kColumn in keys.h
};
struct CatsKey {
    int cap, space;  // the picture, and the one with the mark of the space bar, if it may be that. These two go with the cat,
    Vec at, letter;  // where it is and where its letter pops up, with the place on the keyboard
};
struct Gesture {
    float reach;     // how far the paw is on its way to the key, 1 is on it
    float load;      // how far down the key is, 1 is all the way
    int between;     // what to show in its place on the way between sitting and lying; -1 is resting
};
constexpr int kRun = 12;                         // gestures one after another, a picture each, up to -1
struct Stroke { int to[kRun], down[kRun], up[kRun]; };
struct Step { int key, gesture; };
constexpr int kEach = 3;                         // keys to a cat
struct Face {           // of a sitting cat, in small pictures around `Cel::eye`, over the one that is drawn on the whole cat
    float limits[4];    // how far it looks to the left, right, up and down
    float pupils[2][4]; // and how much further its pupils go
    Placed clear, open[3], mouth; // no face at all; the eyes, or the eyes without pupils and each of these; the mouth
    Placed lids[8], smile[8], yawn[24]; // the eyes a little more shut each, and then all of the face
};
struct Breed {
    Vec sparks[2][2]; // sitting and lying, beside the left ear and the right one, where hearts and sparkles begin
    Cels rest;
    Cels presses[kEach][20]; // of its keys, every gesture; none where there is no picture of it
    Face face;
};

#include "motion_data.h"

constexpr const char *kBreed[NK_BREEDS] = {"cheese", "russian", "ragdoll"};
constexpr float kPi = 3.14159265f;
constexpr double kFrame = 1 / 60.;
constexpr int KEYS = NK_KEYS;
static_assert(sizeof motion::keys / sizeof *motion::keys == KEYS && KEYS == NK_BREEDS * kEach, "motion.json and neko.h disagree about the keys");
enum { LETTER, HEART, SPARKLE }; // the first pictures in motion.json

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
    Mat operator*(const Mat &m) const { // apply m first
        return {a * m.a + c * m.b, b * m.a + d * m.b, a * m.c + c * m.d, b * m.c + d * m.d,
                a * m.tx + c * m.ty + tx, b * m.tx + d * m.ty + ty};
    }
};
float clamp01(float v) { return std::min(1.f, std::max(0.f, v)); }
float smooth(float p) { p = clamp01(p); return p * p * (3 - 2 * p); }
float easeOut(float p) { p = 1 - clamp01(p); return 1 - p * p; }
float mix(float a, float b, float k) { return a + (b - a) * k; }
Vec mix(Vec a, Vec b, float k) { return {mix(a.x, b.x, k), mix(a.y, b.y, k)}; }

struct Press { int key; bool quick; };
constexpr int kWaiting = 3; // presses one cat may be behind

constexpr int kGaze = 13;                        // frames for the eyes to follow
constexpr float kSoftly = 235;                   // px; the further from the pointer than this, the further to the side they look
constexpr int kLookBack = 14, kLookAway = 7, kStopYawn = 10; // frames
constexpr double kYawn = 20;                     // seconds without typing

// From one picture to the next a head goes no more than twice as far as around that, or it jerks. The pictures alone are too
// far apart for it: a cat is put down a hair, px, beside its place then, and is back in it with the next one.
constexpr float kHair = 3, kHairOnTheWay = 15; // the second one between sitting and lying, where everything of it moves
constexpr float kSurely = 0.15f, kClose = 18;

/// It is one picture at a time: resting, or one of the steps of a press; and sitting, a face on it.
struct Cat {
    bool on = true;
    std::array<Step, 3 * kRun> steps{};  // of the press it is at,
    int count = 0, step = 0;             // this many, and the one on screen; at rest after the last
    int bottom = 0, held = 0;            // the first and the last with the key all the way down
    Vec by{};                            // how far beside its place it is,
    std::array<Vec, 4> eyes{};           // and where that put its eyes in the last frames, the latest first
    double shown = 0;                    // when the picture on screen came
    std::array<Press, kWaiting> next{};
    int waiting = 0;
    float low = 0;                       // 0 sitting, 1 lying, evenly in time
    enum Mood { CALM, BLINK, YAWN, SMILE } mood = CALM; // what its face does,
    int at = 0;                          // for so many frames now
    float level = 0;                     // up to motion::shut the eyes, from there on the mouth, too
    bool yawns = false;                  // or it smiles, when both are at it
    float leaves = 0;                    // the level at which something came in between,
    int leaving = 0, leave = 0;          // so many frames ago, of so many
    float looks = 0;                     // 0 at its key or nowhere, 1 at the pointer, evenly in time
    std::array<Vec, kGaze> gaze{};       // where the pointer was in the last frames, the latest first
    bool feels = false;                  // and its face is moving
    bool face = true;                    // it can be seen: not in the pictures of lying, nor on the way there
    const Cel *now = nullptr, *before = nullptr; // the cel on screen, and the one before it
    double nextBlink = 1, nextYawn = 0;  // the second one in time without typing
    bool asleep = false;
    double wakeAt = 0;                   // > 0 while waiting to be woken
    bool waking = false;                 // it gets up faster then
    double happyUntil = -10, petAt = -10, purrUntil = -10;
    float rub = 0;
    bool resting() const { return step == count; }
    bool holds() const { return !resting() && step == held; }
};

struct Letter {
    char shows[16] = {}; // UTF-8; gone together with its keycap
    double born = -10, until = -10;
};
constexpr int kLetters = 3; // over one key at a time: the last one in front of it, the ones before it aside
struct Particle { int image; Vec at; float size; double born; };

// Slow typing is done sitting, fast typing lying down. The two speeds are apart, so that nobody goes back and forth.
constexpr double kLately = 1.2, kFast = 4, kSlow = 2; // presses a second over so long
constexpr float kLieDown = 28, kSitUp = 34, kWake = 24; // frames
constexpr double kQuick = 1 / 3.;                // from one press to the next, for the quick way to press a key
constexpr double kEarly = 0.4;                   // of a frame: one that comes so much too soon is still the next one
constexpr double kSleepAfter[NK_BREEDS] = {240, 360, 120};
constexpr double kLetterLife = 27 * kFrame, kAsideLife = 14 * kFrame, kFades = 9 * kFrame;
constexpr float kFxPx = 90, kFxRise = 90, kFxSmaller = 0.65f; // the one on the left is smaller, and comes a little later
constexpr double kFxLife = 1.5, kFxLater = 0.12;
constexpr int kSmiles = 13;                      // frames until it does
constexpr float kRub = 300;                      // this far over a cat is a stroke
constexpr int kAhead = 8;                        // frames
constexpr float kFaceTill = 0.5f;                // on the way down the eyes close in the pictures of the whole cat from here on

} // namespace

struct NekoCore {
    std::minstd_rand rng;
    std::vector<Image> images{size_t(motion::shapes)};
    std::array<Cat, NK_BREEDS> cats;
    std::vector<int> here;            // the cats there are, from left to right, each before three keys of the same keyboard
    std::vector<Particle> fx;
    std::array<std::array<Letter, kLetters>, KEYS> letters; // the last one first
    std::vector<NkSprite> sprites;
    std::vector<int> soon;
    std::deque<int> sounds;
    std::deque<double> recent; // presses in the last five seconds
    double now = 0, frame = 0;        // the last tick and the last one that was a frame
    double idle = 0, speed = 1;       // seconds without typing, and how fast they go by
    double lastDown = -10, streakFrom = 0, nextSparkle = 0;
    bool lie = false;                 // how the awake ones type at this speed,
    bool lies[2] = {};                // and with the next frame and the one after it: a press may have changed that
    struct Pressed { int key; char shows[16]; };
    std::vector<Pressed> pressed;     // since the last tick
    int clicks = 0;                   // since the last tick
    bool showLetters = true;
    float left = -1e9f; // where the screen ends
    std::array<int, KEYS> held{};     // real keys that are down, for each of the cats' keys
    bool started = false, isPrivate = false;
    float hoverX = 0, hoverY = 0;
    bool hasPointer = false;
    Vec pointer{};
    int hoverCat = NK_HIT_NONE;
    int day = 0;
    int64_t count = 0;

    explicit NekoCore(uint32_t seed) : rng(seed) {
        pressed.reserve(64); // more than fingers can do between two ticks: it stays where it is, and is wiped there
        setCats(7);
        stir();
    }

    float random(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); }

    // ── The keyboard, as long as there are cats for ──
    /// Whoever stays keeps its pose. What was pressed or shown is forgotten, for its place may be another cat's now.
    void setCats(int mask) {
        std::vector<int> chosen;
        for (int b : motion::fromLeft)
            if (mask >> b & 1) chosen.push_back(b);
        if (chosen == here) return;
        here = chosen;
        for (int b = 0; b < NK_BREEDS; b++) {
            Cat &c = cats[size_t(b)];
            const bool on = mask >> b & 1;
            if (on != c.on) c = {};
            c.on = on;
            c.count = c.step = c.waiting = 0;
            c.now = c.before = &cel(b, c);
            stand(c);
        }
        forgetPressed();
        letters.fill({});
        fx.clear();
        releaseKeys();
        hoverCat = NK_HIT_NONE;
    }
    const Board &board() const { return motion::boards[here.size() - 1]; }
    /// The keys are numbered as all nine lie, whoever is there: three to the first cat from the left, and so on.
    static int home(int b) { return int(std::find(motion::fromLeft, motion::fromLeft + NK_BREEDS, b) - motion::fromLeft); }
    static int catOf(int key) { return motion::fromLeft[key / kEach]; }
    int seat(int b) const { return int(std::find(here.begin(), here.end(), b) - here.begin()); }
    /// Where on the keyboard there is a key now.
    const CatsKey &placeOf(int key) const { return motion::keys[seat(catOf(key)) * kEach + key % kEach]; }
    /// The pictures of a cat are placed for the seat it has among all three.
    Placed moved(int b, Placed p) const {
        const Vec from = motion::places[home(b)], to = motion::places[seat(b)];
        return {p.picture, {p.at.x + to.x - from.x, p.at.y + to.y - from.y}};
    }
    int keyAt(float column) const {
        size_t k = 0;
        while (k + 1 < here.size() * kEach && column >= board().upTo[k]) k++;
        return home(here[k / kEach]) * kEach + int(k % kEach);
    }
    /// The space bar has the middle key of the cheese cat; without it, the one that lies where the space bar does.
    int space() const { return cats[NK_CHEESE].on ? home(NK_CHEESE) * kEach + 1 : keyAt(kColumn[AT_SPACE]); }
    int keyFor(Spot spot) const { return spot == NO_SPOT ? NK_KEY_NONE : spot == AT_SPACE ? space() : keyAt(kColumn[spot]); }

    // ── Sitting, lying down, sitting up again ──
    /// What this speed is typed like.
    bool judge() const {
        int lately = 0;
        for (double at : recent) lately += now - at < kLately;
        return lately >= kFast * kLately || (lie && lately >= kSlow * kLately);
    }
    static void settle(Cat &c, float frames, bool lying) {
        c.low = clamp01(c.low + (c.asleep || lying ? frames / kLieDown : -frames / (c.waking ? kWake : kSitUp)));
        if (lying || c.low <= 0) c.waking = false;
    }
    bool settled(const Cat &c) const { return c.low == (c.asleep || lie ? 1 : 0); }

    // ── Presses ──
    void press(int key, bool quick) {
        Cat &c = cats[size_t(catOf(key))];
        if (c.waiting == kWaiting) std::move(c.next.begin() + 1, c.next.end(), c.next.begin()), c.waiting--;
        c.next[size_t(c.waiting++)] = {key, quick};
    }
    /// From wherever the paw is, to the key that waits first.
    void begin(int b, Cat &c, bool shown = true) const {
        const Press p = c.next[0];
        std::move(c.next.begin() + 1, c.next.end(), c.next.begin());
        c.waiting--;
        const int was = c.resting() ? p.key : c.steps[size_t(c.step)].key;
        const Stroke &how = p.quick || c.low > 0 ? motion::fast : motion::slow;
        c.count = c.step = 0;
        auto add = [&c](int key, const int *run) {
            for (; *run >= 0; run++) c.steps[size_t(c.count++)] = {key, *run};
        };
        add(p.key, how.to);
        add(p.key, how.down); // ends all the way down
        c.held = c.bottom = c.count - 1;
        while (c.steps[size_t(c.bottom - 1)].gesture == motion::allTheWay) c.bottom--;
        add(p.key, how.up);
        setOut(b, c, was);
        if (shown) nudge(b, c);
    }
    static float far(Vec a, Vec b) { return std::hypot(a.x - b.x, a.y - b.y); }
    /// How much a head jerks that comes to `at` with the first picture of a press.
    struct SetsOut {
        Vec from, to;                      // where the pictures before and after it have the head
        float went, after, least;          // how far it goes before and after that
        SetsOut(const NekoCore &core, int b, const Cat &c) {
            Cat later = c;
            later.step = 1;
            settle(later, 1, core.lies[0]);
            from = c.eyes[1], to = cel(b, later).eye;
            later.step = 2;
            settle(later, 1, core.lies[1]);
            went = far(from, c.eyes[2]), after = far(cel(b, later).eye, to);
            least = std::max(0.f, went - far(c.eyes[2], c.eyes[3])); // or the step before this one was the jerk
        }
        float jerk(Vec at) const {
            const float one = far(from, at), two = far(at, to);
            return std::max(0.f, one - went - two + kSurely) + std::max(0.f, two - one - after + kSurely) + std::max(0.f, least - one + kSurely);
        }
    };
    /// The first picture is one with the head halfway to where the next one has it: of the paw on its way to the key, or still
    /// on its way from the one that `was` before.
    void setOut(int b, Cat &c, int was) const {
        const int home = c.steps[0].key - c.steps[0].key % kEach, key = c.steps[0].key % kEach;
        const SetsOut on(*this, b, c);
        const float all = far(on.from, on.to), low = smooth(c.low), step = stepOf(c.low);
        float best = 1e9f;
        for (int k : {key, was % kEach})
            for (int g : motion::air) {
                if (g == motion::hop && (k != key || all > kClose)) continue;
                const Cels &of = motion::cats[b].presses[k][g];
                if (!of.count || !drawn(of, step)) continue;
                const Vec at = nearest(of, low).eye;
                const float cost = on.jerk(at) + 0.25f * (far(on.from, at) + far(at, on.to) - all) + (k == key ? 0.f : 1.3f);
                if (cost < best) best = cost, c.steps[0] = {home + k, g};
            }
        c.by = {};
    }
    /// And it is put down where it jerks the least, a hair around its place.
    void nudge(int b, Cat &c) const {
        const SetsOut on(*this, b, c);
        const Vec eye = cel(b, c).eye;
        float best = on.jerk(eye);
        for (float r = 0.25f; r <= (c.low > 0 && c.low < 1 ? kHairOnTheWay : kHair) && best > 0; r += 0.25f)
            for (int i = 0; i < 24; i++) {
                const Vec by{r * std::cos(kPi * float(i) / 12), r * std::sin(kPi * float(i) / 12)};
                if (const float is = on.jerk({eye.x + by.x, eye.y + by.y}); is < best) best = is, c.by = by;
            }
    }
    /// Every other picture is held back so much that the next one goes on from there.
    void follow(int b, Cat &c) const {
        const Vec eye = cel(b, c).eye;
        if (c.resting() || c.step > 0) {
            c.by = {};
            auto then = [&](const std::array<int, KEYS> &held, bool lying) {
                Cat later = c;
                settle(later, 1, lying);
                passed(later);
                later.eyes[1] = eye;
                move(b, later, now + kFrame, held);
                const Vec at = cel(b, later).eye;
                return !later.resting() && later.step == 0 ? Vec{at.x + later.by.x, at.y + later.by.y} : at;
            };
            const Vec next[] = {then(held, true), then(held, false), then({}, true), then({}, false)}; // a key that is held may come up at any time
            const float all = far(c.eyes[1], eye), went = far(c.eyes[1], c.eyes[2]), most = std::min(all, c.low > 0 && c.low < 1 ? kHairOnTheWay : kHair);
            const Vec back = all > 0 ? Vec{(c.eyes[1].x - eye.x) / all, (c.eyes[1].y - eye.y) / all} : Vec{};
            auto jerks = [&](float s) {
                const Vec at{eye.x + back.x * s, eye.y + back.y * s};
                return all - s > went + std::min({far(at, next[0]), far(at, next[1]), far(at, next[2]), far(at, next[3])});
            };
            if (jerks(0)) {
                float s = most;
                for (float less = 0, half; s - less > 0.01f;) half = (less + s) / 2, (jerks(half) ? less : s) = half;
                c.by = {back.x * s, back.y * s};
            }
        }
        c.eyes[0] = {eye.x + c.by.x, eye.y + c.by.y};
    }
    static void passed(Cat &c) { std::move_backward(c.eyes.begin(), c.eyes.end() - 1, c.eyes.end()); }
    static void stand(Cat &c) { c.by = {}, c.eyes.fill(c.now->eye); }
    /// One picture further for every frame that went by. The key all the way down is never left out, however late the frame.
    void move(int b, Cat &c, double t, const std::array<int, KEYS> &held) const {
        if (c.resting()) {
            if (!c.waiting) return;
            begin(b, c);
            c.shown = t;
            return;
        }
        for (int due = std::min(60, int((t - c.shown) / kFrame + kEarly)); due > 0 && !c.resting(); due--) {
            c.shown += kFrame;
            if (c.waiting && c.step >= c.bottom) begin(b, c);
            else if (stays(c, held)) c.shown = t, c.bottom = std::min(c.bottom, c.step - 1); // it has been seen
            else c.step++;
            if (c.step == c.bottom) {
                c.shown = t;
                break;
            }
        }
    }
    static bool stays(const Cat &c, const std::array<int, KEYS> &held) { return c.holds() && held[size_t(c.steps[size_t(c.step)].key)]; }
    /// Between two frames only a press is answered: the paw sets out, and the next frame, whenever it comes, is the next picture.
    /// Nothing takes the place of a key that is all the way down and may not have been seen yet.
    void answer(int b, Cat &c) const {
        if (!c.waiting || (!c.resting() && c.step <= c.bottom)) return;
        begin(b, c);
        c.shown = std::max(frame, now - (1 - kEarly) * kFrame);
    }

    // ── Faces ──
    static float side(float v, float minus, float plus) { return v < 0 ? v * minus : v * plus; }
    /// Where the pointer takes the eyes of a sitting cat.
    Vec towards(int b) const {
        if (!hasPointer) return {};
        const Vec eye = moved(b, {0, motion::cels[motion::cats[b].rest.first].eye}).at, d{pointer.x - eye.x, pointer.y - eye.y};
        const float far = std::sqrt(d.x * d.x + d.y * d.y + kSoftly * kSoftly), *limits = motion::cats[b].face.limits;
        return {side(d.x / far, limits[0], limits[1]), side(d.y / far, limits[2], limits[3])};
    }
    void feel(Cat &c, Cat::Mood mood) {
        c.mood = mood;
        c.at = 0;
        if (mood != Cat::BLINK) c.yawns = mood == Cat::YAWN;
    }
    /// One frame further. Returns whether there is more to come.
    bool express(int b, Cat &c) {
        const bool still = c.resting() && !c.waiting && c.low <= 0 && !c.asleep && !isPrivate;
        if (still) c.face = true;
        if (isPrivate) {
            c.mood = Cat::CALM;
            c.level = c.leaves = motion::shut;
            c.leaving = 0, c.leave = kLookAway;
        } else if (c.mood != Cat::CALM && (!still || (c.mood != Cat::SMILE && now < c.happyUntil))) {
            c.leaves = c.level;
            c.leaving = 0, c.leave = c.mood == Cat::YAWN ? kStopYawn : kLookAway;
            c.mood = Cat::CALM;
        } else if (still && c.mood == Cat::CALM && c.level <= 0) {
            if (now < c.happyUntil) feel(c, Cat::SMILE), c.happyUntil = -10;
            else if (idle >= c.nextYawn) {
                feel(c, Cat::YAWN);
                const double last = kSleepAfter[b] - 4; // it always yawns before it goes to sleep
                c.nextYawn = idle + random(40, 70);
                if (idle < last && c.nextYawn > last - 10) c.nextYawn = last;
            } else if (now >= c.nextBlink) feel(c, Cat::BLINK), c.nextBlink = now + random(2.5f, 6);
        }
        if (c.mood != Cat::CALM) {
            auto play = [&c](const auto &levels) {
                c.level = levels[c.at++];
                if (c.at == int(sizeof levels)) c.mood = Cat::CALM;
            };
            if (c.mood == Cat::BLINK) play(motion::blink);
            else if (c.mood == Cat::YAWN) play(motion::yawn);
            else play(motion::smile);
        } else if (c.level > 0 && !isPrivate) {
            c.level = ++c.leaving < c.leave ? c.leaves * (1 - smooth(float(c.leaving) / float(c.leave))) : 0;
        }
        const float looks = still && c.mood != Cat::YAWN && c.mood != Cat::SMILE ? 1.f : 0.f;
        c.looks = looks > c.looks ? std::min(looks, c.looks + 1.f / kLookBack) : std::max(looks, c.looks - 1.f / kLookAway);
        std::move_backward(c.gaze.begin(), c.gaze.end() - 1, c.gaze.end());
        c.gaze[0] = towards(b);
        if (c.low >= kFaceTill || (c.low > 0 && c.resting() && c.level <= 0 && c.looks <= 0)) c.face = false;
        const Vec first = c.gaze.front(), last = c.gaze.back();
        return c.mood != Cat::CALM || (c.level > 0 && !isPrivate) || c.looks != looks || first.x != last.x || first.y != last.y;
    }
    /// Nobody yawns while there is something to do.
    void stir() {
        idle = 0;
        for (int b = 0; b < NK_BREEDS; b++) cats[size_t(b)].nextYawn = kYawn + 2.2 * home(b);
    }

    // ── What the person does ──
    void key(int k, bool down, const char *shows) {
        if (isPrivate || k < 0 || k >= KEYS || !cats[size_t(catOf(k))].on) return;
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
        if (on) {
            for (int b = 0; b < NK_BREEDS; b++) { // eyes shut from the next picture on, which there is only for sitting and for lying
                Cat &c = cats[size_t(b)];
                c.count = c.step = c.waiting = 0;
                c.low = c.asleep || lie ? 1.f : 0.f;
                c.face = c.low <= 0;
                express(b, c);
                see(b);
                stand(c);
            }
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
        stir();
        std::vector<Cat *> sleepers;
        for (Cat &c : cats)
            if (c.on && c.asleep && c.wakeAt == 0) sleepers.push_back(&c);
        std::shuffle(sleepers.begin(), sleepers.end(), rng);
        for (size_t i = 0; i < sleepers.size(); i++) sleepers[i]->wakeAt = now + 0.08 * double(i); // one after another
        const bool quick = now - lastDown < kQuick;
        if (now - lastDown > 1) streakFrom = now;
        lastDown = now;
        for (const Pressed &p : pressed) {
            press(p.key, quick);
            recent.push_back(now);
            if (!showLetters || !*p.shows) continue;
            auto &over = letters[size_t(p.key)];
            std::move_backward(over.begin(), over.end() - 1, over.end());
            for (int i = 1; i < kLetters; i++) over[size_t(i)].until = std::min(over[size_t(i)].until, now + kAsideLife);
            Letter &l = over[0];
            l = {{}, now, now + kLetterLife};
            std::snprintf(l.shows, sizeof l.shows, "%s", p.shows);
        }
        forgetPressed();
    }
    /// The one in the middle taps the middle one of its keys.
    void clicked() {
        clicks = 0;
        if (isPrivate) return;
        stir();
        const int b = here[(here.size() - 1) / 2];
        if (!cats[size_t(b)].asleep) press(home(b) * kEach + 1, true);
    }

    // ── Petting and effects ──
    /// One beside each ear, where they rise past nothing of the cat.
    void sparkle(int image, int b) {
        const auto &sparks = motion::cats[b].sparks;
        for (int side : {0, 1}) {
            const Vec at = moved(b, {image, mix(sparks[0][side], sparks[1][side], smooth(cats[size_t(b)].low))}).at;
            fx.push_back({image, at, kFxPx * (side ? 1 : kFxSmaller), now + (side ? 0 : kFxLater)});
        }
    }
    void pet(int b) {
        Cat &c = cats[size_t(b)];
        if (!c.on) return;
        c.petAt = now;
        sparkle(HEART, b);
        if (c.asleep) {
            c.purrUntil = now + 12;
            return;
        }
        if (c.mood == Cat::SMILE) c.at = std::min(c.at, kSmiles); // it goes on
        else c.happyUntil = now + 1;
        sounds.push_back(b * 2 + (random(0, 1) < 0.5f));
        stir();
    }
    void hover(float x, float y) {
        int at = hit(x, y);
        if (at >= 0 && at == hoverCat) {
            Cat &c = cats[size_t(at)];
            c.rub += std::hypot(x - hoverX, y - hoverY);
            if (c.rub > kRub && now - c.petAt > 0.7) {
                c.rub = 0;
                pet(at);
            }
        }
        hoverCat = at;
        hoverX = x;
        hoverY = y;
    }
    bool covers(const Placed &p, float x, float y) const {
        const Image &im = images[size_t(p.picture)];
        x -= p.at.x;
        y -= p.at.y;
        return x >= 0 && y >= 0 && x < float(im.w) && y < float(im.h) && im.mask[size_t(int(y) / Image::kCell * im.columns() + int(x) / Image::kCell)] >= 32;
    }
    /// A cat counts where it sits or lies, not where its paw goes for a moment.
    int hit(float x, float y) const {
        for (size_t place = here.size(); place-- > 0;) {
            const int b = here[place];
            const Cels &rest = motion::cats[b].rest;
            if (covers(moved(b, motion::cels[rest.first + (cats[size_t(b)].low < 0.5f ? 0 : rest.count - 1)].body), x, y)) return b;
        }
        if (covers(board().base, x, y)) return NK_HIT_KEYBOARD;
        for (int key = 0; key < KEYS; key++)
            if (cats[size_t(catOf(key))].on && covers({motion::keys[key].cap, placeOf(key).at}, x, y)) return NK_HIT_KEYBOARD;
        return NK_HIT_NONE;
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
    /// `between` two frames, right after the person did something, nothing else moves.
    int tick(double t, bool between) {
        const double dt = started && !between ? std::max(0.0, t - frame) : 0;
        started = true;
        if (!between) frame = t;
        if (int64_t(t) != int64_t(now) || !day) rollDay();
        now = t;
        idle += dt * speed;

        if (!pressed.empty()) typed();
        if (clicks) clicked();
        for (int keys : held)
            if (keys) stir(); // holding a key: someone is there
        while (!recent.empty() && now - recent.front() > 5) recent.pop_front();

        bool moving = false;
        const bool next = isPrivate ? lie : judge();
        lies[0] = between ? lie : next, lies[1] = next; // a frame is judged when it is over
        const float frames = float(dt / kFrame);
        for (int b = 0; b < NK_BREEDS; b++) {
            Cat &c = cats[size_t(b)];
            if (c.wakeAt > 0 && now >= c.wakeAt) {
                c.asleep = false;
                c.waking = true;
                c.wakeAt = 0;
                c.purrUntil = now;
            }
            if (c.on && !c.asleep && !isPrivate && idle >= kSleepAfter[b]) {
                c.asleep = true;
                c.purrUntil = now + 25;
            }
            settle(c, frames, lie);
            if (between) {
                answer(b, c); // what the last frame showed and nobody has seen yet is left out
            } else {
                passed(c);
                move(b, c, now, held);
            }
            if (!between || (!c.resting() && c.step == 0)) follow(b, c);
            for (int n = std::min(60, int(std::lround(frames))); n > 0; n--) c.feels = express(b, c);
            see(b, between);
            c.rub = std::max(0.f, c.rub - float(dt) * kRub / 2);
            moving = moving || !(c.resting() || stays(c, held)) || c.by.x != 0 || c.by.y != 0 || c.waiting || !settled(c) || (c.on && c.feels) || c.wakeAt > 0;
        }
        if (!between) moving = moving || lie != next, lie = next;
        lies[0] = lies[1] = lie;

        bool fast = now - lastDown < 1 && now - streakFrom > 5 && recent.size() >= 20;
        if (fast && now >= nextSparkle) {
            for (int b = 0; b < NK_BREEDS; b++)
                if (cats[size_t(b)].on && !cats[size_t(b)].asleep) sparkle(SPARKLE, b);
            nextSparkle = now + 4;
        }
        bool shows = false;
        for (auto &over : letters)
            for (Letter &l : over)
                if (now < l.until) shows = true;
                else l = {};
        fx.erase(std::remove_if(fx.begin(), fx.end(), [&](const Particle &p) { return now - p.born > kFxLife; }), fx.end());

        draw();
        return moving || !fx.empty() || shows ? NK_LIVELY : NK_SLOW;
    }

    // ── Drawing ──
    static const Cel &nearest(const Cels &of, float low) {
        const Cel *best = motion::cels + of.first;
        for (int i = 1; i < of.count; i++)
            if (std::fabs(motion::cels[of.first + i].low - low) < std::fabs(best->low - low)) best = motion::cels + of.first + i;
        return *best;
    }
    /// What the paw does; -1 is resting. Not all of it is drawn for lying, and only some for the way there.
    static int gesture(int b, const Cat &c) {
        if (c.resting()) return -1;
        const Step &s = c.steps[size_t(c.step)];
        return drawn(motion::cats[b].presses[s.key % kEach][s.gesture], stepOf(c.low)) ? s.gesture : motion::gestures[s.gesture].between;
    }
    /// How far down the pictures nearest to this have it.
    static float stepOf(float low) { return low <= 0 || low >= 1 ? low : nearest(motion::cats[0].presses[0][motion::allTheWay], smooth(low)).low; } // which has all there are
    static bool drawn(const Cels &of, float step) {
        return step <= 0 || (step >= 1 ? motion::cels[of.first + of.count - 1].low == 1 : of.count > 2);
    }
    static const Cel &cel(int b, const Cat &c) {
        const Breed &is = motion::cats[b];
        const int does = gesture(b, c);
        if (does < 0) return nearest(is.rest, smooth(c.low));
        const int key = c.steps[size_t(c.step)].key % kEach;
        return nearest(is.presses[key][does], smooth(c.low));
    }
    /// Takes down which cel comes on the screen.
    void see(int b, bool between = false) {
        Cat &c = cats[size_t(b)];
        const Cel *next = &cel(b, c);
        if (!between) c.before = c.now;
        c.now = next;
    }

    /// The pictures of the next few frames, as far as anyone can tell, and the first ones of every press. For a change of pose
    /// all there are on the way, at once: a processor that is busy for a moment does twice as much in the same time as one that
    /// has a little to do in every frame.
    void lookAhead() {
        soon.clear();
        auto need = [this](const Cel &cel) {
            for (int image : {cel.body.picture, cel.shadow.picture})
                if (std::find(soon.begin(), soon.end(), image) == soon.end()) soon.push_back(image);
        };
        std::array<Cat, NK_BREEDS> later = cats;
        for (int n = 1; n <= kAhead; n++)
            for (int b : here) {
                Cat &c = later[size_t(b)];
                settle(c, 1, lie);
                passed(c);
                move(b, c, now + n * kFrame, {}); // as if no key was held
                c.eyes[0] = cel(b, c).eye;
                need(cel(b, c));
            }
        for (int b : here) {
            Cat c = cats[size_t(b)];
            const Breed &is = motion::cats[b];
            need(cel(b, c)); // as it is now, or its key is held
            Cat next = c;
            settle(next, 1, lie);
            passed(next);
            for (const Cat &from : {c, next}) // pressed before the next frame, or with it
                for (int way = from.low > 0; way < kEach * 2; way += from.low > 0 ? 2 : 1) { // quickly, or sitting not so quickly
                    Cat then = from;
                    then.next[0] = {home(b) * kEach + way / 2, way % 2 > 0};
                    then.waiting = 1;
                    begin(b, then, false);
                    if (const Cel &on = cel(b, then); on.low <= 0 || on.low >= 1) need(on); // on the way there it comes unforeseen: too many pictures for one in a hundred
                }
            if (settled(c)) continue;
            for (int i = 0; i < is.rest.count; i++) {
                const Cel &on = motion::cels[is.rest.first + (lie ? i : is.rest.count - 1 - i)];
                if (lie ? on.low > c.low : on.low < c.low) need(on);
            }
        }
    }

    void add(int image, const Mat &m, float alpha = 1) { sprites.push_back({image, m.a, m.b, m.c, m.d, m.tx, m.ty, alpha, nullptr, 0, 0}); }
    void put(const Placed &p, float down = 0) { add(p.picture, Mat::move(p.at.x, p.at.y + down)); }

    /// The face goes with the head, and looks at the pointer or at the key it presses.
    void drawFace(int b) {
        const Cat &c = cats[size_t(b)];
        const Face &is = motion::cats[b].face;
        const Cel &on = *c.now;
        const float looks = smooth(c.looks);
        Vec by{};
        for (int i = 0; i < kGaze; i++) {
            const float s = std::sin(kPi * float(i + 1) / (kGaze + 1)), much = s * s * 2 / (kGaze + 1) * looks;
            by = {by.x + c.gaze[size_t(i)].x * much, by.y + c.gaze[size_t(i)].y * much};
        }
        const float u = by.x / (by.x < 0 ? is.limits[0] : is.limits[1]), v = by.y / (by.y < 0 ? is.limits[2] : is.limits[3]);
        if (!c.resting()) {
            const Step &s = c.steps[size_t(c.step)];
            const float much = (1 - looks) * motion::gestures[s.gesture].reach;
            const Vec key = motion::glance[s.key % kEach];
            Cat later = c;
            if (!stays(c, held)) later.step++;
            // The face swings a little less than the head.
            by = {by.x + key.x * much, by.y + key.y * much + 0.135f * (c.before->eye.y + cel(b, later).eye.y - 2 * on.eye.y)};
        }
        const Vec eye = moved(b, {0, {on.eye.x + c.by.x, on.eye.y + c.by.y}}).at;
        const float co = std::cos(on.turn), si = std::sin(on.turn);
        const Mat head{co, si, -si, co, eye.x, eye.y};
        auto put = [&](const Placed &p, Vec at) { add(p.picture, head * Mat::move(p.at.x + at.x, p.at.y + at.y)); };
        put(is.clear, {});
        const int level = int(c.level + 0.5f);
        if (level > motion::shut) return put((c.yawns ? is.yawn : is.smile)[level - motion::shut - 1], by);
        put(level ? is.lids[level - 1] : is.open[0], by);
        for (int i : {0, 1})
            if (!level && is.open[i + 1].picture >= 0) put(is.open[i + 1], {by.x + side(u, is.pupils[i][0], is.pupils[i][1]), by.y + side(v, is.pupils[i][2], is.pupils[i][3])});
        put(is.mouth, {by.x * 0.35f, by.y * 0.35f});
    }

    void drawLetter(int key, int aside) {
        const Letter &l = letters[size_t(key)][size_t(aside)];
        const float age = float((now - l.born) / kFrame), alpha = 1 - smooth(1 - float((l.until - now) / kFades));
        const float pops = age <= 5 ? 0.6f + 0.54f * std::sin(kPi * 0.63f * age / 5) : 1 + 0.095f * std::max(0.f, 1 - (age - 5) / 3);
        const Image &cap = images[LETTER];
        const float edge = left + float(cap.w) * 0.57f; // for the middle of a keycap when it pops up
        const Vec by = motion::aside, front = placeOf(key).letter;
        Vec at{front.x + float(aside) * by.x, front.y + float(aside) * by.y};
        if (front.x + (kLetters - 1) * by.x < edge) at = {std::max(front.x, edge - float(seat(catOf(key)) * kEach + key % kEach) * by.x), front.y - float(aside * cap.h) * 1.15f}; // no room at the side: above
        const Mat m = Mat::move(at.x, at.y - 24 * smooth(age / 8) - age * 10 / 27) * Mat::scale(pops * (1 - 0.12f * smooth((age - 19) / 8)));
        add(LETTER, m * Mat::move(-float(cap.w) / 2, -float(cap.h) / 2), alpha);
        float wide = 0; // in letter heights; the letters of East Asia are wider
        for (const char *c = l.shows; *c; c++) wide += (*c & 0xC0) == 0x80 ? 0 : *c & 0x80 ? 1 : 0.68f;
        sprites.push_back({NK_TEXT, m.a, m.b, m.c, m.d, m.tx, m.ty, alpha, l.shows, float(cap.w) * std::min(0.6f, 0.76f / wide), 0x211925});
    }

    void draw() {
        sprites.clear();
        const Cel *cels[NK_BREEDS];
        float down[KEYS] = {};
        for (int b = 0; b < NK_BREEDS; b++) {
            const Cat &c = cats[size_t(b)];
            const int does = gesture(b, c);
            cels[b] = c.now;
            if (does >= 0) down[c.steps[size_t(c.step)].key] = std::nearbyint(motion::travel * motion::gestures[does].load);
        }
        put(board().shadow);
        auto beside = [this](int b, Placed p) { return moved(b, {p.picture, {p.at.x + cats[size_t(b)].by.x, p.at.y + cats[size_t(b)].by.y}}); };
        for (int b : here) put(beside(b, cels[b]->shadow));
        put(board().base);
        for (int b : here)
            for (int k = home(b) * kEach, end = k + kEach; k < end; k++)
                put({k == space() ? motion::keys[k].space : motion::keys[k].cap, placeOf(k).at}, down[k]);
        for (int b : here) { // whoever is further right is further down, and in front
            put(beside(b, cels[b]->body));
            if (cats[size_t(b)].face) drawFace(b);
        }
        for (int k = 0; k < KEYS; k++)
            for (int i = 0; i < kLetters; i++)
                if (now < letters[size_t(k)][size_t(i)].until) drawLetter(k, i);
        for (const Particle &p : fx) {
            float t = float(now - p.born);
            if (t < 0) continue;
            const Image &im = images[size_t(p.image)];
            float s = p.size / float(std::max(1, std::max(im.w, im.h))) * mix(0.5f, 1, easeOut(t / 0.18f));
            add(p.image, Mat::move(p.at.x, p.at.y - kFxRise * easeOut(t / 1.1f)) * Mat::scale(s) * Mat::move(-float(im.w) / 2, -float(im.h) / 2),
                1 - clamp01((t - 0.4f) / 1.1f));
        }
    }
};

struct NkScript {
    enum Kind { DOWN, UP, CLICK, PET, PRIVATE, PUBLIC, LOOK };
    struct Event { double at; Kind kind; int what; char shows[8]; Vec where; };
    std::vector<Event> events;
    size_t next = 0;

    void add(double at, Kind kind, int what = 0, const char *shows = "") {
        Event e{at, kind, what, {}, {}};
        std::snprintf(e.shows, sizeof e.shows, "%s", shows);
        events.push_back(e);
    }
    void type(double from, double rate, const std::string &text) {
        for (size_t i = 0; i < text.size(); i++) {
            double at = from + (double(i) + 0.3 * std::sin(double(i) * 2.1)) / rate; // people do not type like a metronome
            Spot spot = spotForCharacter(text[i]);
            if (spot == NO_SPOT) continue;
            const char letter[] = {char(std::toupper(text[i])), 0};
            add(at, DOWN, spot, text[i] == '\n' ? "↵" : text[i] == '\b' ? "⌫" : text[i] == ' ' ? "␣" : letter);
            add(at + std::min(0.07, 0.45 / rate), UP, spot);
        }
    }
};

extern "C" {

NekoCore *nk_create(uint32_t seed) { return new NekoCore(seed); }
void nk_destroy(NekoCore *c) { delete c; }

int nk_image_count(void) { return int(sizeof motion::pictures / sizeof *motion::pictures); }
int nk_shape_count(void) { return motion::shapes; }
const char *nk_image_path(int i) {
    static const std::vector<std::string> paths = [] {
        std::vector<std::string> all;
        for (const char *p : motion::pictures) all.push_back(std::string(p) + ".png");
        return all;
    }();
    return paths[size_t(i)].c_str();
}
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

double nk_scene_width(const NekoCore *c) { return c->board().scene.x; }
double nk_scene_height(const NekoCore *c) { return c->board().scene.y; }
double nk_points_per_px(void) { return motion::ptPerPx; }

NkRect nk_content(const NekoCore *c) {
    double l = 1e9, t = 1e9, r = -1e9, b = -1e9;
    auto holds = [&](const Placed &p) {
        const Image &im = c->images[size_t(p.picture)];
        l = std::min(l, double(p.at.x));
        t = std::min(t, double(p.at.y));
        r = std::max(r, double(p.at.x) + im.w);
        b = std::max(b, double(p.at.y) + im.h);
    };
    holds(c->board().base);
    for (int cat : c->here) {
        const Cels &rest = motion::cats[cat].rest;
        for (int i : {0, rest.count - 1}) holds(c->moved(cat, motion::cels[rest.first + i].body));
    }
    return {l, t, r - l, b - t};
}

void nk_set_cats(NekoCore *c, int mask) { c->setCats(mask); }
void nk_set_left(NekoCore *c, double x) { c->left = float(x); }
void nk_set_rest_speed(NekoCore *c, double speed) { c->speed = speed; }

int nk_key_for_mac(const NekoCore *c, int keycode, int keyboard) { return c->keyFor(spotForMac(keycode, keyboard)); }
int nk_key_for_windows(const NekoCore *c, int scancode, int e0) { return c->keyFor(spotForWindows(scancode, e0)); }
void nk_key(NekoCore *c, int key, int down, const char *shows) { c->key(key, down != 0, shows); }
void nk_set_letters(NekoCore *c, int on) { c->setLetters(on != 0); }
void nk_release_keys(NekoCore *c) { c->releaseKeys(); }
void nk_set_private(NekoCore *c, int on) { c->setPrivate(on != 0); }

void nk_click(NekoCore *c) { c->clicks++; }

int nk_tick(NekoCore *c, double now) { return c->tick(now, false); }
int nk_answer(NekoCore *c, double now) { return c->tick(now, true); }
int nk_sprites(NekoCore *c, const NkSprite **out) {
    *out = c->sprites.data();
    return int(c->sprites.size());
}

int nk_soon(NekoCore *c, const int **out) {
    c->lookAhead();
    *out = c->soon.data();
    return int(c->soon.size());
}

int nk_hit(const NekoCore *c, double x, double y) { return c->hit(float(x), float(y)); }
void nk_hover(NekoCore *c, double x, double y) { c->hover(float(x), float(y)); }
void nk_look(NekoCore *c, double x, double y) { c->hasPointer = true, c->pointer = {float(x), float(y)}; }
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
    nk_set_cats(c, 7);
    c->now = 100;
    Cat &cat = c->cats[NK_CHEESE]; // caught in the middle of a press
    cat.steps[0] = {c->space(), motion::allTheWay};
    cat.count = 1;
    for (int b = 0; b < NK_BREEDS; b++) c->see(b), c->stand(c->cats[size_t(b)]);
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
        } else if (kind == "private") {
            f >> to;
            s->add(from, NkScript::PRIVATE);
            s->add(to, NkScript::PUBLIC);
        } else if (kind == "look") {
            Vec at{};
            f >> at.x >> at.y;
            s->add(from, NkScript::LOOK);
            s->events.back().where = at;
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
        case NkScript::DOWN: c->key(c->keyFor(Spot(e.what)), true, e.shows); break;
        case NkScript::UP: c->key(c->keyFor(Spot(e.what)), false, nullptr); break;
        case NkScript::CLICK: nk_click(c); break;
        case NkScript::PET: c->pet(e.what); break;
        case NkScript::PRIVATE: c->setPrivate(true); break;
        case NkScript::PUBLIC: c->setPrivate(false); break;
        case NkScript::LOOK: nk_look(c, e.where.x, e.where.y); break;
        }
    }
}

} // extern "C"
