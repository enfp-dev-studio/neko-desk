// Plain checks of the rules the cats follow. Build and run: ./tests/run.sh
#include "../core/keys.h"

// What motion_data.h is made of, as in core/neko.cpp.
struct Vec { float x, y; };
struct Placed { int picture; Vec at; };
struct Cel { float low; Placed body, shadow; Vec eye; float turn; };
struct Cels { int first, count; };
struct Board { Vec scene; Placed base, shadow; float upTo[9]; };
struct CatsKey { int cap, space; Vec at, letter; };
struct Gesture { float reach, load; int between; };
constexpr int kRun = 12;
struct Stroke { int to[kRun], down[kRun], up[kRun]; };
struct Step { int key, gesture; };
struct Face { float limits[4], pupils[2][4]; Placed clear, open[3], mouth, lids[8], smile[8], yawn[24]; };
struct Breed { Vec sparks[2][2]; Cels rest; Cels presses[3][20]; Face face; };
#include "motion_data.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(x) \
    do { \
        if (!(x)) { failures++; std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x); } \
    } while (0)

constexpr int kGestures = int(sizeof motion::gestures / sizeof *motion::gestures);
static int place(int b) { return int(std::find(motion::fromLeft, motion::fromLeft + 3, b) - motion::fromLeft); }

struct Desk {
    NekoCore *core;
    int mask = 7;
    double t = 100;
    explicit Desk(uint32_t seed = 3) : core(nk_create(seed)) {
        std::vector<uint8_t> solid(1600 * 1400, 255);
        for (int i = 0; i < nk_shape_count(); i++) nk_set_image(core, i, i < 3 ? 65 : 1300, i < 3 ? 65 : 800, solid.data(), 1600);
        nk_tick(core, t);
    }
    void cats(int which) { nk_set_cats(core, mask = which); }
    /// Which seat a cat has among those that are there, and how far that is from its own among all three.
    int seat(int b) const {
        int n = 0;
        for (int i = 0; i < place(b); i++) n += mask >> motion::fromLeft[i] & 1;
        return n;
    }
    Vec moved(int b, Vec at) const {
        const Vec from = motion::places[place(b)], to = motion::places[seat(b)];
        return {at.x + to.x - from.x, at.y + to.y - from.y};
    }
    const CatsKey &spot(int key) const { return motion::keys[seat(motion::fromLeft[key / 3]) * 3 + key % 3]; }
    int answer(double after) { return nk_answer(core, t + after); } // so long after the last frame, before the next one
    ~Desk() { nk_destroy(core); }
    int step(double dt = 1 / 60.) { return nk_tick(core, t += dt); }
    void steps(int n) { while (n-- > 0) step(); }
    void down(int key, const char *shows = nullptr) { nk_key(core, key, 1, shows); }
    void up(int key) { nk_key(core, key, 0, nullptr); }
    void tap(int key, const char *shows = nullptr) { down(key, shows), up(key); }
    void rest(double seconds) { for (double e = t + seconds; t < e;) step(0.05); }
    int64_t count() { int64_t n; nk_today(core, &n); return n; }
    std::vector<NkSprite> all() {
        const NkSprite *s;
        int n = nk_sprites(core, &s);
        return {s, s + n};
    }
    int times(const std::string &path) { // how many of this picture there are
        int n = 0;
        for (auto &s : all()) n += s.image >= 0 && path == nk_image_path(s.image);
        return n;
    }
    bool shows(const std::string &path) { return times(path) > 0; }

    /// What a cat's picture is of. Two things that look the same are told apart by nothing, so the first is taken.
    struct Is {
        int cel = -1, key = -1, gesture = -1; // of the nine keys
        float low = -1, load = 0, reach = 0;
        int lids = 0, smile = 0, yawn = 0; // of its face, how far
        bool face = false;
        Vec eye{};                         // where the middle of its eyes is in that picture,
        Vec by{};                          // and how far beside its place that has been put
        bool resting() const { return cel >= 0 && gesture < 0; }
    };
    std::array<double, 3> bare{-1, -1, -1}; // since when a cat that sits and rests has no face over it
    Is cat(int b = NK_CHEESE) {
        Is it = body(b);
        const Face &face = motion::cats[b].face;
        auto step = [&](const Placed *of, int n) {
            for (int i = 0; i < n; i++)
                if (times(nk_image_path(of[i].picture))) return i + 1;
            return 0;
        };
        it.face = step(&face.clear, 1);
        it.lids = step(face.lids, 8), it.smile = step(face.smile, 8), it.yawn = step(face.yawn, 24);
        if (it.face) CHECK((step(face.open, 1) > 0) + (it.lids > 0) + (it.smile > 0) + (it.yawn > 0) == 1); // one pair of eyes
        else CHECK(!it.lids && !it.smile && !it.yawn);
        // It comes back when the cat sits again and rests; for the frame before, the eyes in the picture itself are open as well.
        double &since = bare[size_t(b)];
        if (it.face || it.low != 0 || it.key >= 0) since = -1;
        else if (since < 0) since = t;
        CHECK(since < 0 || t - since < 1.5 / 60);
        if (it.cel >= 0) it.eye = motion::cels[it.cel].eye;
        return it;
    }
    Is body(int b) {
        const Breed &is = motion::cats[b];
        for (auto &s : all()) {
            Is it;
            float least = 15.1f;
            auto seek = [&](const Cels &of, Is what) {
                for (int i = of.first; i < of.first + of.count; i++) {
                    const Placed &p = motion::cels[i].body;
                    const Vec at = moved(b, p.at), by{s.tx - at.x, s.ty - at.y};
                    if (s.image != p.picture || std::hypot(by.x, by.y) >= least) continue;
                    least = std::hypot(by.x, by.y);
                    it = what, it.cel = i, it.low = motion::cels[i].low, it.by = by;
                }
            };
            if (s.image < 0) continue;
            seek(is.rest, {});
            for (int k = 0; k < 3; k++)
                for (int g = 0; g < kGestures; g++) seek(is.presses[k][g], Is{-1, place(b) * 3 + k, g, 0, motion::gestures[g].load, motion::gestures[g].reach});
            if (it.cel >= 0) return it;
        }
        return {};
    }
    std::string pose(int b = NK_CHEESE) { Is is = cat(b); return is.low == 0 ? "sit" : is.low == 1 ? "lie" : is.low < 0 ? "" : "between"; }
    bool shut(int b) { Is is = cat(b); return is.low == 1 || is.lids == motion::shut || is.smile || is.yawn; } // lying, they always are
    float depth(int key) { // 0 up, 1 all the way down
        const CatsKey &is = motion::keys[key];
        const Vec at = spot(key).at;
        for (auto &s : all())
            if (s.image >= 0 && (s.image == is.cap || s.image == is.space) && s.tx == at.x && s.ty >= at.y && s.ty <= at.y + motion::travel) return (s.ty - at.y) / motion::travel;
        return -1; // it is not there
    }
    std::string keys() { // v is down, - on its way
        std::string all_;
        for (int k = 0; k < NK_KEYS; k++) all_ += depth(k) > 0.99f ? 'v' : depth(k) > 0.01f ? '-' : '.';
        return all_;
    }
    void type(double perSecond, double seconds) {
        for (double e = t + seconds; t < e - 1e-6; step())
            if (t >= next - 1e-6) tap(int(typed++ * 5 % 9)), next = std::max(t, next) + 1 / perSecond;
    }
    size_t typed = 0;
    double next = 0; // press
    std::string letters() { // up at the moment, from the left
        std::string words;
        for (auto &s : all())
            if (s.image == NK_TEXT) words += s.text;
        return words;
    }
};

static void countsEveryPress() {
    Desk d;
    for (int i = 0; i < 100; i++) d.tap(i * 5 % 9), d.step(0.05);
    CHECK(d.count() == 100);
    d.tap(0), d.tap(2); // two keys within one tick
    d.step();
    CHECK(d.count() == 102);
    d.tap(NK_KEY_NONE); // a volume key
    nk_click(d.core);   // the mouse is never counted
    d.step();
    CHECK(d.count() == 102);
}
static void onePressFromBeginningToEnd() {
    for (const char *pose : {"sit", "lie"})
        for (int key = 0; key < NK_KEYS; key++) {
            Desk d;
            if (*pose == 'l') d.type(8, 2), d.steps(32);
            const int b = motion::fromLeft[key / 3];
            CHECK(d.keys() == "........." && d.cat(b).resting() && d.pose(b) == pose);
            d.tap(key);
            CHECK(d.step() == NK_LIVELY);
            Desk::Is is = d.cat(b);
            CHECK(is.key == key && is.reach > 0.1f && is.reach < 0.9f && is.load == 0); // it sets out in the very next picture, and the key waits for it
            int moves = 0, down = 0, all = 0;
            float last = is.reach;
            for (; !is.resting() && all < 60; all++, d.step(), is = d.cat(b)) {
                CHECK(is.key == key && d.pose(b) == pose);
                for (int k = 0; k < NK_KEYS; k++) CHECK(d.depth(k) == (k == key ? std::nearbyint(motion::travel * is.load) / motion::travel : 0)); // the paw and the key are together
                if (is.load > 0) CHECK(is.reach == 1);
                if (!moves && is.load > 0) moves = all;
                if (!down) CHECK(is.reach >= last); // straight there
                down += is.load == 1;
                last = is.reach;
                for (int other = 0; other < NK_BREEDS; other++) CHECK(other == b || d.cat(other).resting());
            }
            CHECK(moves == 1 && down >= (*pose == 's' ? 3 : 1) && all <= 20);
            CHECK(d.keys() == "........." && d.pose(b) == pose);
        }
}
/// Whenever between two frames a key goes down, the paw sets out at once and the key follows with the next frame.
static void answersBetweenFrames() {
    constexpr double frame = 1 / 60.;
    for (const char *pose : {"sit", "lie"})
        for (double after : {0.01, 0.3, 0.6, 0.8, 0.99}) // of a frame
            for (int key = 0; key < NK_KEYS; key++) {
                Desk d;
                if (*pose == 'l') d.type(8, 2), d.steps(32);
                const int b = motion::fromLeft[key / 3];
                const std::string where = d.pose(b);
                d.down(key);
                CHECK(d.answer(after * frame) == NK_LIVELY);
                const Desk::Is sets = d.cat(b);
                CHECK(sets.key == key && sets.reach > 0.1f && sets.load == 0 && d.keys() == "........." && d.pose(b) == where);
                d.up(key);
                d.answer(after * frame);
                CHECK(d.cat(b).cel == sets.cel);
                d.step();
                CHECK(d.depth(key) > 0 && d.depth(key) < 1 && d.cat(b).load > 0);
                for (int other = 0; other < NK_BREEDS; other++) CHECK(other == b || d.cat(other).resting());
            }
    // After a while with hardly any frames, whenever the next one comes.
    for (double wait : {0.05, 0.5, 0.95}) {
        Desk d;
        d.tap(4);
        d.answer(0.03);
        d.step(0.03 + wait * frame);
        CHECK(d.depth(4) > 0 && d.depth(4) < 1);
    }
    // A key that has just come down stays for the frame.
    Desk d;
    d.down(4);
    while (d.depth(4) < 1) d.step();
    d.up(4), d.down(3);
    d.answer(0.5 * frame);
    CHECK(d.keys() == "....v....");
    // Nobody else moves for it, and nothing gets faster by it.
    Desk one, two;
    one.type(8, 0.6), two.type(8, 0.6);
    for (int i = 0; i < 60; i++) {
        one.step(), two.step();
        for (double after : {0.2, 0.5, 0.9}) two.answer(after * frame);
        for (int b = 0; b < NK_BREEDS; b++) CHECK(one.cat(b).cel == two.cat(b).cel);
    }
}
static void aHeldKeyStaysDown() {
    Desk d;
    d.down(4);
    d.rest(500);
    CHECK(d.count() == 1 && d.keys() == "....v...." && d.pose() == "sit");
    for (int b = 0; b < NK_BREEDS; b++) CHECK(d.pose(b) == "sit" && !nk_purring(d.core)); // someone is there
    for (int i = 0; i < 20 && d.step() != NK_SLOW; i++) {} // someone may blink
    CHECK(d.step() == NK_SLOW);
    d.up(4);
    CHECK(d.step() == NK_LIVELY && d.keys() == "....-....");
    d.steps(30);
    CHECK(d.keys() == "........." && d.cat().resting());
    // Shift held and other keys typed, over the other cats' keys and over its own.
    d.down(0), d.steps(10);
    d.tap(8), d.steps(3);
    CHECK(d.keys() == "v.......v");
    d.down(4), d.steps(4);
    CHECK(d.depth(0) == 1 && d.depth(4) == 1); // three cats, three keys at once
    d.down(2), d.steps(5);
    CHECK(d.depth(0) == 0 && d.depth(2) == 1);
    d.up(2), d.steps(20);
    CHECK(d.depth(0) == 0 && d.depth(2) == 0 && d.depth(4) == 1); // it does not press the first one again: nobody typed it
    nk_release_keys(d.core);
    d.steps(20);
    CHECK(d.keys() == ".........");
}
static void pressesInTheSameFrame() {
    Desk d;
    d.tap(1), d.tap(4), d.tap(7);
    d.steps(5);
    CHECK(d.keys() == ".v..v..v."); // three cats at once
    d.rest(1);
    d.tap(3), d.tap(5); // too quick for one of them, but both are seen
    std::string seen;
    for (int i = 0; i < 30; i++) {
        d.step();
        for (int k : {3, 5})
            if (d.depth(k) == 1 && (seen.empty() || seen.back() != char('1' + k))) seen += char('1' + k);
        CHECK(d.depth(3) == 0 || d.depth(5) == 0);
    }
    CHECK(seen == "46");
}
static void comesUpBetweenPressesOfOneKey() {
    for (int gap = 3; gap <= 30; gap++) // frames
        for (int key : {0, 4, 8}) {
            Desk d;
            std::string way;
            for (int i = 0; i < 4 * gap + 40; i++) {
                if (i % gap == 0 && i < 4 * gap) d.tap(key);
                d.step();
                const char now = d.depth(key) == 1 ? 'v' : d.depth(key) == 0 ? '^' : '-';
                if (now != '-' && (way.empty() || way.back() != now)) way += now;
                if (gap <= 11 && i > gap && i < 3 * gap) CHECK(d.cat(motion::fromLeft[key / 3]).reach > 0.6f); // the paw stays over the key for the next one
            }
            CHECK(way == "^v^v^v^v^");
        }
}
/// Any keys at any moment, some of them held over the next ones: every press is seen, on its key, and everyone is still again soon.
static void everyPressIsSeen() {
    for (int seed = 1; seed <= 24; seed++) {
        std::srand(unsigned(seed));
        auto chance = [] { return std::rand() / (RAND_MAX + 1.); };
        const double rates[] = {1.5, 3, 5, 8, 11, 15};
        const double rate = rates[seed % 6];
        const bool even = seed <= 6, between = seed % 2; // answered before the next frame, or with it
        Desk d{uint32_t(seed)};
        std::map<int, int> sent, seen;
        std::multimap<double, int> ups;
        bool isUp[NK_KEYS];
        std::fill(isUp, isUp + NK_KEYS, true);
        double next = d.t + 0.004, last = 0, dt = 1 / 60.;
        auto look = [&](bool stays) { // on the screen till the next frame
            int down[NK_BREEDS] = {};
            for (int k = 0; k < NK_KEYS; k++) {
                const float deep = d.depth(k);
                if (deep > 0) {
                    const Desk::Is is = d.cat(motion::fromLeft[k / 3]);
                    CHECK(is.key == k && is.load > 0); // never a key without a paw on it
                    down[k / 3]++;
                }
                if (!stays) continue;
                if (isUp[k] && deep == 1) seen[k]++, isUp[k] = false;
                if (deep < 0.5f) isUp[k] = true;
            }
            for (int n : down) CHECK(n <= 1);
        };
        for (int i = 0; i < 900 || d.t < last + 0.5; i++) {
            if (seed % 4 == 0 || seed % 4 == 3) dt = (1 + (i % 7 == 3)) / 60.; // a frame is late now and then
            while (true) { // what happens until the next one
                const bool up = !ups.empty() && (ups.begin()->first <= next || i >= 900);
                const double at = up ? ups.begin()->first : i < 900 ? next : 1e9;
                if (at >= d.t + dt) break;
                if (up) {
                    d.up(ups.begin()->second);
                    ups.erase(ups.begin());
                } else {
                    const int key = int(chance() * 9);
                    d.down(key), sent[key]++;
                    ups.insert({at + 0.03 + 0.12 * chance(), key});
                    last = at;
                    next += (even ? 1 : -std::log(1 - chance()) * 0.7 + 0.3) / rate;
                }
                if (between) d.answer(at - d.t), look(false);
            }
            look(true);
            d.step(dt);
            look(false);
        }
        int sentAll = 0, seenAll = 0;
        for (int k = 0; k < NK_KEYS; k++) sentAll += sent[k], seenAll += seen[k];
        CHECK(even || rate > 8 ? seenAll > sentAll * (rate > 12 ? 0.9 : 0.97) : seenAll == sentAll); // more than three behind are let go
        CHECK(d.count() == sentAll && d.keys() == ".........");
        for (int b = 0; b < NK_BREEDS; b++) CHECK(d.cat(b).resting() || d.cat(b).low < 1); // half a second after the last
    }
}
static void lateFramesLeaveNoPressOut() {
    for (double dt : {1 / 25., 1 / 12., 0.25}) {
        Desk d;
        for (int key = 0; key < NK_KEYS; key++) {
            bool seen = false;
            d.tap(key);
            for (int i = 0; i < 12; i++) d.step(dt), seen = seen || d.depth(key) == 1;
            CHECK(seen && d.keys() == ".........");
        }
    }
}
static void liesDownForFastTyping() {
    struct { double rate; int changes; } steady[] = {{1, 0}, {1.7, 0}, {2, 0}, {2.5, 0}, {3, 0}, {4, 1}, {6, 1}, {10, 1}, {15, 1}};
    for (auto [rate, changes] : steady) {
        Desk d;
        int seen = 0;
        std::string last = "sit";
        for (int i = 0; i < 1000; i++) {
            d.type(rate, 0.01);
            if (d.pose() != "between" && d.pose() != last) seen++, last = d.pose();
        }
        CHECK(seen == changes);
        d.rest(3);
        CHECK(d.pose() == "sit"); // and up again when it is over
    }
    Desk d;
    int seen = 0;
    std::string last = "sit";
    for (int i = 0; i < 4400; i++) { // faster and faster, then slower and slower
        d.type(1 + 9 * std::max(0., std::sin(3.14159 * i / 4000)), 0.01);
        if (d.pose() != "between" && d.pose() != last) seen++, last = d.pose();
    }
    CHECK(seen == 2);
}
static void liesDownAndSitsUpEvenly() {
    Desk d;
    int down = 0, up = 0, from = 0, to = 0;
    float most = 0, last = 0;
    for (int i = 0; i < 240; i++) {
        if (i < 60 && i % 9 == 0) d.tap(8);
        d.step();
        const float low = d.cat().low; // it presses nothing
        CHECK(low == d.cat(NK_RUSSIAN).low);
        down += low > last, up += low < last;
        if (low < last) from = from ? from : i, to = i;
        most = std::max(most, std::fabs(low - last));
        if (i == 54) CHECK(low > 0); // from the fifth press on
        last = low;
    }
    CHECK(down >= 27 && down <= 28 && up >= 26 && to - from >= 30 && to - from <= 34 && last == 0 && most < 0.08f);
}
static void pressesOnTheWay() {
    for (int later = 0; later < 40; later++)
        for (int key : {3, 4, 5}) {
            Desk d;
            for (int i = 0; i < 5; i++) d.tap(8), d.steps(9);
            for (int part : {0, 1}) { // lying down, and later sitting up
                if (part) while (d.cat().low == 1) d.step();
                d.steps(later);
                d.tap(key);
                bool seen = false;
                float last = d.cat().low;
                for (int i = 0; i < 16; i++) {
                    d.step();
                    const Desk::Is is = d.cat();
                    CHECK(is.cel >= 0 && std::fabs(is.low - last) < 0.2f); // no going back and forth between the two poses
                    last = is.low;
                    seen = seen || d.depth(key) == 1;
                }
                CHECK(seen);
                d.rest(part ? 2 : 0.6);
                if (!part) d.tap(8), d.steps(9), d.tap(8), d.steps(9), d.tap(8), d.steps(9), d.tap(8), d.steps(9), d.tap(8), d.steps(40);
            }
        }
}
static void clickTapsOnce() {
    Desk d;
    nk_click(d.core);
    d.steps(3);
    CHECK(d.keys() == "....v...." && d.letters().empty());
    d.rest(1);
    for (int i = 0; i < 20; i++) nk_click(d.core), d.rest(0.1);
    CHECK(d.pose() == "sit" && d.count() == 0); // however many: it is not typing
    for (int mask = 1; mask < 8; mask++) {
        Desk e;
        e.cats(mask);
        nk_click(e.core);
        e.steps(3);
        int key = int(e.keys().find('v'));
        CHECK(key % 3 == 1 && mask >> motion::fromLeft[key / 3] & 1); // by a cat that is there
    }
    d.cats(1 << NK_RAGDOLL);
    d.rest(130);
    CHECK(d.pose(NK_RAGDOLL) == "lie");
    nk_click(d.core);
    d.rest(1);
    CHECK(d.pose(NK_RAGDOLL) == "lie" && d.depth(7) == 0); // only typing wakes them
}
static void excitedAfterFiveFastSeconds() {
    Desk d;
    d.type(10, 4.5);
    CHECK(!d.shows("fx/sparkle.png") && d.pose() == "lie");
    d.type(10, 1);
    CHECK(d.times("fx/sparkle.png") == 6); // two for each of them
    d.rest(5);
    CHECK(!d.shows("fx/sparkle.png"));
}
static void fallsAsleepInOrderAndWakesFast() {
    Desk d;
    d.rest(119);
    CHECK(d.pose(NK_RAGDOLL) == "sit" && !nk_purring(d.core));
    d.rest(2);
    CHECK(d.pose(NK_RAGDOLL) == "lie" && d.pose(NK_CHEESE) == "sit" && nk_purring(d.core));
    d.rest(120);
    CHECK(d.pose(NK_CHEESE) == "lie" && d.pose(NK_RUSSIAN) == "sit");
    d.rest(120);
    CHECK(d.pose(NK_RUSSIAN) == "lie");
    d.tap(0);
    CHECK(d.step() == NK_LIVELY);
    CHECK(d.cat(NK_RUSSIAN).key == 0); // the press is seen at once, even now
    d.steps(2);
    CHECK(d.depth(0) == 1);
    d.steps(33);
    for (int b = 0; b < NK_BREEDS; b++) CHECK(d.pose(b) == "sit" && !d.shut(b)); // awake within 0.6 s
}
static void blinks() {
    Desk d;
    int shut = 0;
    for (int i = 0; i < 60 * 19; i++) {
        const int last = d.cat().lids;
        d.step();
        const Desk::Is is = d.cat();
        CHECK(is.resting() && std::abs(is.lids - last) <= 2 && d.keys() == ".........");
        shut += is.lids == motion::shut && last != is.lids;
    }
    CHECK(shut >= 3 && shut <= 9);
}
static void pettingMakesHeartsAndASound() {
    Desk d;
    CHECK(nk_next_sound(d.core) == nullptr);
    nk_pet(d.core, NK_RUSSIAN);
    d.steps(20);
    CHECK(d.shows("fx/heart.png") && d.cat(NK_RUSSIAN).smile == 8 && !d.cat().smile);
    const char *s = nk_next_sound(d.core);
    CHECK(s && std::strstr(s, "russian"));
    for (int i = 0; i < 4; i++) { // it goes on
        d.steps(45), nk_pet(d.core, NK_RUSSIAN), d.step();
        CHECK(d.cat(NK_RUSSIAN).smile == 8);
    }
    d.rest(2.5);
    CHECK(!d.shows("fx/heart.png") && !d.cat(NK_RUSSIAN).smile);
}
/// The first yawn comes after a rest, one cat after the other, and another one right before falling asleep.
static void yawns() {
    Desk d;
    std::map<int, double> first, last;
    int most[NK_BREEDS] = {}, was[NK_BREEDS] = {};
    for (const double from = d.t; d.t - from < 365;) {
        d.step();
        for (int b = 0; b < NK_BREEDS; b++) {
            const Desk::Is is = d.cat(b);
            CHECK(std::abs(is.yawn - was[b]) <= 2 && !(is.yawn && d.pose(b) != "sit"));
            if (is.yawn && !first.count(b)) first[b] = d.t - from;
            if (is.yawn) last[b] = d.t - from;
            was[b] = is.yawn;
            most[b] = std::max(most[b], is.yawn);
        }
    }
    for (int b = 0; b < NK_BREEDS; b++) CHECK(first[b] > 19 && first[b] < 27 && most[b] == 24);
    CHECK(last[NK_RAGDOLL] > 115 && last[NK_RAGDOLL] < 120 && last[NK_CHEESE] > 235 && last[NK_CHEESE] < 240 && last[NK_RUSSIAN] > 355 && last[NK_RUSSIAN] < 360);
    // Something to do puts an end to it, and does not wait for that.
    for (int later = 1; later < 110; later += 6)
        for (int what : {0, 1, 2}) {
            Desk e;
            e.rest(19.9);
            while (!e.cat(NK_RUSSIAN).lids) e.step();
            e.steps(later);
            if (what == 0) e.tap(0);
            if (what == 1) nk_pet(e.core, NK_RUSSIAN);
            if (what == 2) nk_set_private(e.core, 1);
            int yawn = e.cat(NK_RUSSIAN).yawn;
            CHECK(what != 2 || (yawn == 0 && e.shut(NK_RUSSIAN)));
            for (int i = 0; i < 12; i++) {
                e.step();
                const Desk::Is is = e.cat(NK_RUSSIAN);
                CHECK(is.yawn <= yawn);
                yawn = is.yawn;
                if (what == 0 && i == 3) CHECK(e.depth(0) == 1);
            }
            CHECK(yawn == 0);
            e.steps(20);
            CHECK(what != 1 || e.cat(NK_RUSSIAN).smile == 8);
        }
}
/// Eyes go where the pointer is, evenly, and no further than they can. On the way down they shut in the picture of the whole cat.
static void looksAtThePointer() {
    auto mouth = [](Desk &d, int b) { // where it is, and nothing else of the face is always there
        for (auto &s : d.all())
            if (s.image == motion::cats[b].face.mouth.picture) return Vec{s.tx, s.ty};
        return Vec{};
    };
    auto eyes = [](Desk &d, int b) {
        const Face &f = motion::cats[b].face;
        for (auto &s : d.all()) {
            if (s.image == f.open[0].picture) return Vec{s.tx - f.open[0].at.x, s.ty - f.open[0].at.y};
            for (const Placed &p : f.lids)
                if (s.image == p.picture) return Vec{s.tx - p.at.x, s.ty - p.at.y};
        }
        return Vec{-1, -1};
    };
    Desk d;
    Vec middle[NK_BREEDS];
    for (int b = 0; b < NK_BREEDS; b++) middle[b] = eyes(d, b);
    CHECK(middle[0].x == d.cat(0).eye.x && middle[0].y == d.cat(0).eye.y);
    for (auto [x, y] : {std::pair(-9000., -9000.), {9000., -9000.}, {9000., 9000.}, {-9000., 9000.}, {0., 9000.}}) {
        nk_look(d.core, x, y);
        CHECK(d.step() == NK_LIVELY);
        for (int i = 0; i < 40; i++) {
            Vec was[NK_BREEDS];
            for (int b = 0; b < NK_BREEDS; b++) was[b] = eyes(d, b);
            d.step();
            for (int b = 0; b < NK_BREEDS; b++) CHECK(std::hypot(eyes(d, b).x - was[b].x, eyes(d, b).y - was[b].y) < 2.6f);
        }
        for (int b = 0; b < NK_BREEDS; b++) {
            const Vec now = eyes(d, b);
            const float *limits = motion::cats[b].face.limits, dx = now.x - middle[b].x, dy = now.y - middle[b].y;
            if (x) CHECK((x < 0) == (dx < 0) && std::fabs(dx) > 1);
            CHECK((y < 0) == (dy < 0) && std::fabs(dy) > 1);
            CHECK(dx >= -limits[0] && dx <= limits[1] && dy >= -limits[2] && dy <= limits[3]);
        }
    }
    while (d.step() == NK_LIVELY) {}
    CHECK(d.step() == NK_SLOW); // and nothing is left to do
    const Vec still = mouth(d, 0);
    nk_set_private(d.core, 1);
    nk_look(d.core, 9000, 0);
    d.steps(40);
    CHECK(d.step() == NK_SLOW && d.shut(0) && std::hypot(eyes(d, 0).x - middle[0].x, eyes(d, 0).y - middle[0].y) < 0.01f && mouth(d, 0).y != still.y);
    nk_set_private(d.core, 0);
    d.type(9, 2);
    d.steps(10);
    for (int b = 0; b < NK_BREEDS; b++) CHECK(!d.cat(b).face && d.pose(b) == "lie");
    d.rest(3);
    for (int b = 0; b < NK_BREEDS; b++) CHECK(d.cat(b).face);
}
/// Whatever is pressed after whatever, at any speed: from one picture to the next no head goes more than twice as far as around
/// that. What the screen shows is the last picture before it asks for the next one, so an answer takes the place of a frame.
template <int b> static void noHeadJerks() {
    int frames[3] = {}, jerks[3] = {};                     // sitting, on the way, lying
    float most = 0;
    for (const char *keys : {"0", "1", "2", "01", "12", "02", "012", "001122", "0212011"})
        for (double rate : {0.8, 1.5, 2., 3., 4., 5., 6.5, 8., 10., 12., 15.})
            for (double after : {-1., 0.1, 0.8}) {         // with the next frame, or so long after the last one
                Desk d;
                d.cats(1 << b);
                d.step();
                const int first = place(b) * 3, n = int(std::max(12., rate * 4));
                std::vector<Vec> eyes;
                std::vector<float> low, beside;
                int typed = 0;
                for (int f = 0; f < int(n / rate * 60) + 60; f++) {
                    if (typed < n && f >= int(typed / rate * 60) + 6) {
                        d.tap(first + keys[size_t(typed++) % std::strlen(keys)] - '0');
                        if (after > 0) d.answer(after / 60);
                    }
                    const Desk::Is is = d.body(b);
                    if (is.cel < 0) { CHECK(is.cel >= 0); return; }
                    const Vec at = motion::cels[is.cel].eye;
                    eyes.push_back({at.x + is.by.x, at.y + is.by.y}), low.push_back(is.low), beside.push_back(std::hypot(is.by.x, is.by.y));
                    d.step();
                }
                auto far = [&](size_t i) { return i == 0 || i >= eyes.size() ? 0 : std::hypot(eyes[i].x - eyes[i - 1].x, eyes[i].y - eyes[i - 1].y); };
                for (size_t i = 1; i + 1 < eyes.size(); i++) {
                    const int how = low[i] == 0 && low[i - 1] == 0 ? 0 : low[i] == 1 && low[i - 1] == 1 ? 2 : 1;
                    frames[how]++;
                    if (beside[i] > 3.1f) CHECK(std::any_of(low.begin() + int(i - std::min(i, size_t(9))), low.begin() + int(std::min(low.size(), i + 9)), [](float l) { return l > 0 && l < 1; })); // only when the pose changes
                    if (far(i) > far(i - 1) + far(i + 1) + 0.02f && far(i) > 0.34f) {
                        jerks[how]++, most = std::max(most, how == 1 ? 0 : far(i));
                        if (std::getenv("JERKS")) std::printf("%d %s %.1f %.1f at %zu: %.2f %.2f %.2f low %.2f\n", b, keys, rate, after, i, far(i - 1), far(i), far(i + 1), low[i]);
                    }
                }
            }
    std::printf("%s: jerks sitting %d of %d, on the way %d of %d, lying %d of %d\n", motion::pictures[motion::cels[motion::cats[b].rest.first].body.picture], jerks[0], frames[0], jerks[1], frames[1], jerks[2], frames[2]);
    CHECK(jerks[0] == 0 && jerks[2] == 0 && jerks[1] == 0);
}
/// The same with all three of them, typing as it comes: the speed changes all the time, and so do their poses.
template <int part> static void noHeadJerksHoweverOneTypes() {
    int frames = 0, jerks = 0;
    for (uint32_t seed = part; seed < 160; seed += 8) {
        std::minstd_rand rng(seed + 1);
        auto random = [&](double a, double b) { return a + (b - a) * double(rng() - rng.min()) / double(rng.max() - rng.min()); };
        Desk d(seed + 1);
        double rate = 0, next = 0;
        std::vector<std::pair<double, int>> ups;
        std::array<std::vector<Vec>, 3> eyes;
        for (int f = 0; f < 1500; f++) {
            const double t = f / 60.;
            if (f % 150 == 0) rate = std::array<double, 11>{0, 0, 0.7, 1, 2, 3, 4, 5, 6, 10, 15}[size_t(random(0, 10.99))], next = std::max(next, t);
            for (size_t i = ups.size(); i-- > 0;)
                if (ups[i].first <= t) d.up(ups[i].second), ups.erase(ups.begin() + long(i));
            if (rate > 0 && t >= next) {
                const int key = int(random(0, 8.99));
                d.down(key), ups.push_back({t + random(0.03, 0.12), key});
                next = t + (seed / 8 % 2 ? -std::log(random(1e-9, 1)) : 1) / rate;
                d.answer(random(0.001, 0.015));
            }
            for (int b = 0; b < 3; b++) {
                const Desk::Is is = d.body(b);
                if (is.cel < 0) { CHECK(is.cel >= 0); return; }
                const Vec at = motion::cels[is.cel].eye;
                eyes[size_t(b)].push_back({at.x + is.by.x, at.y + is.by.y});
            }
            d.step();
        }
        for (int b = 0; b < 3; b++) {
            const auto &at = eyes[size_t(b)];
            auto far = [&](size_t i) { return std::hypot(at[i].x - at[i - 1].x, at[i].y - at[i - 1].y); };
            for (size_t i = 2; i + 1 < at.size(); i++) {
                frames++;
                if (far(i) <= far(i - 1) + far(i + 1) + 0.02f || far(i) <= 0.34f) continue;
                jerks++;
                if (std::getenv("JERKS")) std::printf("R%d seed %u at %zu: %.2f %.2f %.2f\n", b, seed, i, far(i - 1), far(i), far(i + 1));
            }
        }
    }
    std::printf("typing as it comes: jerks %d of %d\n", jerks, frames);
    CHECK(jerks == 0);
}
/// And with keys that are held for long, at speeds that go back and forth between sitting and lying: a press may turn a cat round
/// that is on its way. In all of these a head has jerked before.
template <int part> static void noHeadJerksWhenAPressTurnsThem() {
    constexpr uint32_t seeds[] = {9, 20, 28, 45, 47, 48, 58, 100, 124, 142, 148, 200};
    int frames = 0, jerks = 0;
    for (size_t n = part; n < std::size(seeds); n += 4) {
        const uint32_t seed = seeds[n];
        std::minstd_rand rng(seed + 1);
        auto random = [&](double a, double b) { return a + (b - a) * double(rng() - rng.min()) / double(rng.max() - rng.min()); };
        Desk d(seed + 1);
        double rate = 1, next = 0;
        int key = 0;
        std::vector<std::pair<double, int>> ups;
        std::array<std::vector<Vec>, 3> eyes;
        for (int f = 0; f < 3000; f++) {
            const double t = f / 60.;
            if (f % 40 == 0) rate = std::array<double, 6>{0.8, 1.7, 2.3, 4.2, 6, 9}[size_t(random(0, 5.99))];
            if (f % 90 == 0) key = int(random(0, 8.99));
            for (size_t i = ups.size(); i-- > 0;)
                if (ups[i].first <= t) d.up(ups[i].second), ups.erase(ups.begin() + long(i));
            if (t >= next) {
                const int k = random(0, 1) < 0.7 ? key : int(random(0, 8.99));
                const double most = random(0, 1) < 0.3 ? 0.9 : 0.12;
                d.down(k), ups.push_back({t + random(0.02, most), k});
                next = t + random(0.6, 1.4) / rate;
                if (seed % 2) d.answer(random(0.001, 0.015));
            }
            for (int b = 0; b < 3; b++) {
                const Desk::Is is = d.body(b);
                if (is.cel < 0) { CHECK(is.cel >= 0); return; }
                const Vec at = motion::cels[is.cel].eye;
                eyes[size_t(b)].push_back({at.x + is.by.x, at.y + is.by.y});
            }
            d.step();
        }
        for (const auto &at : eyes) {
            auto far = [&](size_t i) { return std::hypot(at[i].x - at[i - 1].x, at[i].y - at[i - 1].y); };
            for (size_t i = 2; i + 1 < at.size(); i++) frames++, jerks += far(i) > far(i - 1) + far(i + 1) + 0.02f && far(i) > 0.34f;
        }
    }
    std::printf("keys held, speeds back and forth: jerks %d of %d\n", jerks, frames);
    CHECK(jerks == 0);
}
static void choosesCats() {
    for (int mask = 1; mask < 8; mask++) {
        Desk d;
        d.cats(mask);
        d.step();
        std::vector<int> here; // from the left
        for (int b : motion::fromLeft)
            if (mask >> b & 1) here.push_back(b);
        const Board &board = motion::boards[here.size() - 1];
        CHECK(nk_scene_width(d.core) == board.scene.x && nk_scene_height(d.core) == board.scene.y);
        for (int b = 0; b < 3; b++) CHECK((d.cat(b).cel >= 0) == bool(mask >> b & 1));
        // One keyboard, three keys long for every cat, and the keys of whoever is not there are not either.
        std::map<int, int> times;
        for (auto &s : d.all()) times[s.image]++;
        for (const Board &any : motion::boards) CHECK(times[any.base.picture] == (&any == &board) && times[any.shadow.picture] == (&any == &board));
        int caps = 0;
        for (int key = 0; key < NK_KEYS; key++) CHECK((d.depth(key) == 0) == bool(mask >> motion::fromLeft[key / 3] & 1));
        for (const char *name : {"blue", "yellow", "orange", "pink", "blue-space", "pink-space"}) caps += d.times(std::string("scene/keyboard/") + name + ".png");
        CHECK(size_t(caps) == here.size() * 3);
        // Every place on the real keyboard is one of the keys there are, in the same order, and each of them is for some.
        std::map<int, int> column; // of the board, for how many places
        float last = 0;
        std::vector<int> spots;
        for (int i = 0; i < SPOTS; i++)
            if (i != AT_SPACE) spots.push_back(i);
        std::sort(spots.begin(), spots.end(), [](int a, int b) { return kColumn[a] < kColumn[b]; });
        for (int i : spots) {
            for (int code = 0; code < 0x80; code++) {
                if (spotForMac(code, NK_ANSI) != i) continue;
                const int key = nk_key_for_mac(d.core, code, NK_ANSI);
                CHECK(key >= 0 && mask >> motion::fromLeft[key / 3] & 1);
                CHECK(d.spot(key).at.x >= last);
                last = d.spot(key).at.x;
                column[key]++;
            }
        }
        const int space = nk_key_for_mac(d.core, 0x31, NK_ANSI);
        CHECK(space == (mask & 1 ? 4 : mask == 2 ? 1 : mask == 4 ? 7 : 6)); // cheese's middle one, the only one's, one of the two in the middle
        CHECK(column.size() == here.size() * 3 - (mask == 7));              // of the nine it has one to itself
        CHECK(nk_key_for_windows(d.core, 0x39, 0) == space && motion::keys[space].space >= 0);
        const int mark = motion::keys[space].space;
        for (auto &s : d.all())
            if (s.image == mark) CHECK(s.tx == d.spot(space).at.x && s.ty == d.spot(space).at.y);
        CHECK(times[mark] == 1);
        for (int key = 0; key < NK_KEYS; key++) {
            const bool is = mask >> motion::fromLeft[key / 3] & 1;
            const int64_t before = d.count();
            d.tap(key, "A"), d.steps(4);
            CHECK(d.depth(key) == (is ? 1 : -1) && d.letters() == (is ? "A" : "") && d.count() == before + is); // nothing pops up where nothing is
            d.rest(1);
        }
        // Everything there ever is stays within the window, letters aside included.
        for (int key = 0; key < NK_KEYS; key++) d.tap(key, "A"), d.tap(key, "B"), d.tap(key, "C");
        for (int i = 0; i < 30; i++) {
            d.step();
            for (auto &s : d.all())
                if (!s.image) CHECK(s.tx >= 0 && s.ty >= 0 && s.tx + s.a * 65 <= board.scene.x && s.ty + s.d * 65 <= board.scene.y);
        }
        NkRect c = nk_content(d.core);
        CHECK(c.x >= 0 && c.y >= 0 && c.w > 0 && c.h > 0);
        CHECK(nk_hit(d.core, d.spot(here.back() == NK_CHEESE ? 5 : place(here.back()) * 3 + 2).at.x + 60, d.spot(place(here.back()) * 3 + 2).at.y + 60) != NK_HIT_NONE);
    }
}
static void othersComeInTheMiddleOfTyping() {
    for (int from = 1; from < 8; from++)
        for (int to = 1; to < 8; to++) {
            if (from == to) continue;
            Desk d;
            d.cats(from);
            const int stays = from & to;
            for (int i = 0; i < 60; i++) d.down(nk_key_for_mac(d.core, i * 7 % 0x30, NK_ANSI), "A"), d.step();
            d.down(nk_key_for_mac(d.core, 0, NK_ANSI), "A"); // since the last frame
            std::map<int, float> low;
            for (int cat = 0; cat < 3; cat++) low[cat] = d.cat(cat).low;
            d.cats(to);
            d.step(1e-4);
            CHECK(d.letters().empty() && d.keys().find('v') == std::string::npos && d.keys().find('-') == std::string::npos);
            for (int cat = 0; cat < 3; cat++) {
                CHECK((d.cat(cat).cel >= 0) == bool(to >> cat & 1) && (!(to >> cat & 1) || d.cat(cat).resting()));
                if (stays >> cat & 1) CHECK(std::fabs(d.cat(cat).low - low[cat]) < 0.1f); // it does not jump up
            }
            d.up(nk_key_for_mac(d.core, 0, NK_ANSI)); // of a key that was down before
            d.steps(5);
            for (int k = 0; k < NK_KEYS; k++) CHECK(d.depth(k) <= 0);
            const int key = nk_key_for_mac(d.core, 0x0F, NK_ANSI);
            d.down(key, "R"), d.steps(4);
            CHECK(d.depth(key) == 1 && d.letters() == "R");
        }
}
static void theCardShowsAPress() {
    Desk d;
    nk_set_cats(d.core, 1);
    nk_pose_for_card(d.core); // all three
    CHECK(d.keys() == "....v...." && d.cat().key == 4);
    for (int b = 0; b < NK_BREEDS; b++) CHECK(d.cat(b).cel >= 0);
}
static void newDayStartsFromZero() {
    Desk d;
    nk_load_today(d.core, 20200101, 5000);
    CHECK(d.count() == 0);
    int64_t n;
    int today = nk_today(d.core, &n);
    nk_load_today(d.core, today, 5000);
    CHECK(d.count() == 5000);
}
static void staysOnScreen() {
    NkRect screens[] = {{0, 0, 1000, 800}, {1000, 0, 1000, 800}};
    double x = 5000, y = -900;
    nk_keep_on_screen(&x, &y, 300, 200, screens, 2);
    CHECK(x == 1700 && y == 0);
    x = 900, y = 100; // mostly on the second screen
    nk_keep_on_screen(&x, &y, 300, 200, screens, 2);
    CHECK(x == 1000 && y == 100);
}
static void passwordsMoveNothing() {
    Desk d;
    d.down(4), d.steps(5);
    CHECK(d.keys() == "....v....");
    nk_set_private(d.core, 1);
    for (int i = 0; i < 60; i++) {
        CHECK(d.keys() == ".........");
        for (int b = 0; b < NK_BREEDS; b++) CHECK(d.shut(b) && d.pose(b) == "sit");
        d.tap(i % 9);
        nk_click(d.core);
        d.step();
    }
    CHECK(d.count() == 1);
    nk_set_private(d.core, 0);
    d.rest(1);
    CHECK(d.keys() == "........." && !d.shut(NK_CHEESE)); // nothing was kept for later
    d.type(8, 2);
    CHECK(d.pose() == "lie" || d.cat().low == 1);
    nk_set_private(d.core, 1);
    d.rest(500);
    CHECK(d.pose() == "lie" && d.shut(NK_CHEESE) && !nk_purring(d.core)); // it stays as it is
    nk_set_private(d.core, 0);
    d.tap(0), d.rest(3);
    CHECK(d.pose() == "sit" && d.keys() == ".........");
}
static void passwordsShutEveryEye() {
    // Whatever the three are doing at the moment: about to lie down, on the way, just lying, about to sit up, on the way.
    for (int later = 0; later < 200; later += 3) {
        Desk d;
        for (int i = 0; i < 34 + later; i++) {
            if (i < 34 && i % 8 == 0) d.tap(i % 9);
            d.step();
        }
        d.tap(1), d.tap(2), d.tap(4), d.step(); // some of them wait
        nk_set_private(d.core, 1);
        for (int i = 0; i < 60; i++) {
            for (int b = 0; b < NK_BREEDS; b++) CHECK(d.shut(b));
            CHECK(d.keys() == ".........");
            d.step();
        }
    }
}
static void lettersPopUpAndAreGone() {
    Desk d;
    d.tap(1, "ㅎ"), d.step();
    d.tap(2, "ㅏ"), d.step();
    d.tap(0), d.step(); // nothing to show
    CHECK(d.letters() == "ㅎㅏ");
    const char *kept = nullptr; // where the core has the letter
    for (auto &s : d.all())
        if (s.image == NK_TEXT) kept = s.text;
    CHECK(kept && !std::strcmp(kept, "ㅏ"));
    for (int i = 0; i < 20; i++) CHECK(d.step() == NK_LIVELY);
    for (int i = 0; i < 20; i++) d.step();
    CHECK(d.letters().empty() && kept && !*kept); // from memory, too
    auto size = [&](const char *shows) {
        for (auto &s : d.all())
            if (s.image == NK_TEXT && !std::strcmp(s.text, shows)) return std::hypot(s.a, s.b);
        return 0.f;
    };
    d.tap(0, "A"), d.step();
    d.step(1e-4);
    CHECK(std::fabs(size("A") - 0.6f) < 0.15f);
    for (int i = 0; i < 12; i++) d.step();
    CHECK(std::fabs(size("A") - 1) < 0.01f);
    d.tap(0, "B"), d.tap(2, "C"), nk_tick(d.core, d.t);
    CHECK(d.letters() == "BAC" && size("B") == 0.6f && size("A") > 0.9f); // the one that was there steps aside
    for (int i = 0; i < 60; i++) d.tap(i % 9, "A"), d.step();
    nk_set_private(d.core, 1);
    CHECK(d.letters().empty());      // gone at once, and nothing new
    d.tap(0, "A"), d.step();
    CHECK(d.letters().empty());
    nk_set_private(d.core, 0);
    d.tap(0, "A"), d.step();
    nk_set_letters(d.core, 0);
    CHECK(d.letters().empty());
    d.tap(0, "A"), d.step();
    CHECK(d.letters().empty() && d.count() == 68);
    nk_set_letters(d.core, 1);
    d.tap(0, "a name far too long for a keycap"), d.step();
    CHECK(d.letters() == "a name far too ");
}
/// Whatever is pressed at once, and however fast: every letter is there for a while, whole, and none lies over another.
static void lettersNeverCoverEachOther() {
    for (int seed = 0; seed < 42; seed++) {
        std::srand(unsigned(seed));
        Desk d{uint32_t(seed)};
        const int mask = seed % 7 + 1;
        d.cats(mask);
        const double left = seed % 2 ? nk_content(d.core).x : 0; // at the edge of the screen, or away from it
        nk_set_left(d.core, left);
        std::vector<int> keys;
        for (int key = 0; key < NK_KEYS; key++)
            if (mask >> motion::fromLeft[key / 3] & 1) keys.push_back(key);
        std::map<std::string, int> frames; // how long each is there and can be read
        int typed = 0;
        for (int i = 0; i < 600; i++) {
            std::map<int, int> now;
            if (i < 540 && i % 4 == 0 && std::rand() % 3) // up to 15 a second, a few of them at once
                for (int n = 1 + std::rand() % 5; n-- > 0;) {
                    const int key = keys[size_t(std::rand()) % keys.size()];
                    if (now[key]++ == (std::rand() % 20 ? 1 : 3)) break; // mostly two of a key, sometimes three
                    if (now[key] > 3) break;
                    d.tap(key, std::to_string(typed).c_str());
                    frames[std::to_string(typed++)] = 0;
                }
            d.step();
            struct Box { float x, y, half; };
            std::vector<Box> boxes;
            for (auto &s : d.all()) {
                if (!s.image) boxes.push_back({s.tx + s.a * 65 / 2, s.ty + s.d * 65 / 2, s.a * 65 / 2});
                if (s.image == NK_TEXT && s.alpha > 0.5f) frames[s.text]++;
            }
            for (const Box &one : boxes) CHECK(one.x - one.half >= left);
            for (size_t a = 0; a < boxes.size(); a++)
                for (size_t b = 0; b < a; b++) {
                    const float room = boxes[a].half + boxes[b].half;
                    CHECK(std::fabs(boxes[a].x - boxes[b].x) >= room || std::fabs(boxes[a].y - boxes[b].y) >= room);
                }
        }
        for (auto &[text, n] : frames) CHECK(n >= 4);
        CHECK(typed > 120);
    }
}
static void everyKeyHasItsPlace() {
    // Codes from HIToolbox/Events.h and the Windows scan code table, checked against what is printed on the keys.
    struct { char key; int mac, windows; } keys[] = {
        {'a', 0x00, 0x1E}, {'s', 0x01, 0x1F}, {'d', 0x02, 0x20}, {'f', 0x03, 0x21}, {'h', 0x04, 0x23}, {'g', 0x05, 0x22}, {'z', 0x06, 0x2C},
        {'x', 0x07, 0x2D}, {'c', 0x08, 0x2E}, {'v', 0x09, 0x2F}, {'b', 0x0B, 0x30}, {'q', 0x0C, 0x10}, {'w', 0x0D, 0x11}, {'e', 0x0E, 0x12},
        {'r', 0x0F, 0x13}, {'y', 0x10, 0x15}, {'t', 0x11, 0x14}, {'1', 0x12, 0x02}, {'2', 0x13, 0x03}, {'3', 0x14, 0x04}, {'4', 0x15, 0x05},
        {'6', 0x16, 0x07}, {'5', 0x17, 0x06}, {'=', 0x18, 0x0D}, {'9', 0x19, 0x0A}, {'7', 0x1A, 0x08}, {'-', 0x1B, 0x0C}, {'8', 0x1C, 0x09},
        {'0', 0x1D, 0x0B}, {']', 0x1E, 0x1B}, {'o', 0x1F, 0x18}, {'u', 0x20, 0x16}, {'[', 0x21, 0x1A}, {'i', 0x22, 0x17}, {'p', 0x23, 0x19},
        {'\n', 0x24, 0x1C}, {'l', 0x25, 0x26}, {'j', 0x26, 0x24}, {'\'', 0x27, 0x28}, {'k', 0x28, 0x25}, {';', 0x29, 0x27}, {'\\', 0x2A, 0x2B},
        {',', 0x2B, 0x33}, {'/', 0x2C, 0x35}, {'n', 0x2D, 0x31}, {'m', 0x2E, 0x32}, {'.', 0x2F, 0x34}, {'\t', 0x30, 0x0F}, {' ', 0x31, 0x39},
        {'`', 0x32, 0x29}, {'\b', 0x33, 0x0E}};
    for (auto &k : keys) {
        Spot spot = spotForCharacter(k.key);
        CHECK(spot != NO_SPOT && spotForMac(k.mac, NK_ANSI) == spot && spotForWindows(k.windows, 0) == spot);
    }
    for (int c = 'a'; c <= 'z'; c++) // every letter has a key of its own
        for (int other = 'a'; other < c; other++) CHECK(spotForCharacter(char(c)) != spotForCharacter(char(other)));
    CHECK(spotForMac(0x32, NK_ISO) == AT_Z && spotForMac(0x0A, NK_ISO) == AT_Q);  // the key by the left shift, the key by 1
    CHECK(spotForMac(0x32, NK_JIS) == AT_Q && spotForMac(0x2A, NK_JIS) == AT_SEMICOLON && spotForMac(0x2A, NK_ISO) == AT_SEMICOLON);
    CHECK(spotForMac(0x66, NK_JIS) == AT_PAW && spotForMac(0x68, NK_JIS) == AT_PAW_R); // eisu, kana
    CHECK(spotForMac(0x5D, NK_JIS) == AT_P && spotForMac(0x5E, NK_JIS) == AT_SLASH);     // yen, underscore
    CHECK(spotForWindows(0x56, 0) == AT_Z && spotForWindows(0x7D, 0) == AT_P && spotForWindows(0x73, 0) == AT_SLASH);
    CHECK(spotForWindows(0x72, 0) == AT_PAW_R && spotForWindows(0x38, 1) == AT_PAW_R); // hangul, on its own or as right alt
    CHECK(spotForWindows(0x1C, 1) == AT_ENTER && spotForWindows(0x53, 1) == AT_BACK);
    // Keys that type nothing have a name to show, all others leave it to the layout.
    for (auto &k : keys) {
        bool letter = k.key > ' ';
        CHECK((nk_key_name_for_mac(k.mac, NK_ANSI) == nullptr) == letter && (nk_key_name_for_windows(k.windows, 0) == nullptr) == letter);
    }
    CHECK(!std::strcmp(nk_key_name_for_mac(0x66, NK_JIS), "英数") && !std::strcmp(nk_key_name_for_mac(0x66, NK_ANSI), "한자"));
    CHECK(!std::strcmp(nk_key_name_for_windows(0x4B, 0), "4") && !std::strcmp(nk_key_name_for_windows(0x4B, 1), "←"));
    CHECK(spotForMac(0x48, NK_ANSI) == NO_SPOT && spotForWindows(0x30, 1) == NO_SPOT); // volume up
    for (int keypad : {0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5B, 0x5C}) CHECK(spotForMac(keypad, NK_ANSI) != NO_SPOT);
    // The rows of a touch typist's fingers; the space bar has a key to itself.
    Desk d;
    const char *const zones[] = {"qaz1`\t", "wsx2", "edc3", "rfvtgb45", " ", "yhnujm67", "ik,8", "ol.9", "p;/0-=[]\\'\n\b"};
    for (int k = 0; k < NK_KEYS; k++)
        for (auto &is : keys) CHECK((std::strchr(zones[k], is.key) != nullptr) == (nk_key_for_mac(d.core, is.mac, NK_ANSI) == k));
    CHECK(nk_key_for_mac(d.core, 0x38, NK_ANSI) == 0 && nk_key_for_mac(d.core, 0x3C, NK_ANSI) == 8 && nk_key_for_mac(d.core, 0x7B, NK_ANSI) == 8); // shifts, an arrow
    const int keypad[3][3] = {{0x59, 0x5B, 0x5C}, {0x56, 0x57, 0x58}, {0x53, 0x54, 0x55}}, scan[3][3] = {{0x47, 0x48, 0x49}, {0x4B, 0x4C, 0x4D}, {0x4F, 0x50, 0x51}};
    for (int row = 0; row < 3; row++)
        for (int k = 0; k < 3; k++) CHECK(nk_key_for_mac(d.core, keypad[row][k], NK_ANSI) == 6 + k && nk_key_for_windows(d.core, scan[row][k], 0) == 6 + k); // three columns
    CHECK(nk_key_for_mac(d.core, 0x48, NK_ANSI) == NK_KEY_NONE && nk_key_for_windows(d.core, 0x30, 1) == NK_KEY_NONE);
    // Two cats share it between the two hands, one has it all in three parts.
    for (int mask = 1; mask < 8; mask++) {
        d.cats(mask);
        const int cats = (mask & 1) + (mask >> 1 & 1) + (mask >> 2);
        for (auto &is : keys) {
            const int key = nk_key_for_mac(d.core, is.mac, NK_ANSI), at = d.seat(motion::fromLeft[key / 3]) * 3 + key % 3;
            CHECK(key == nk_key_for_windows(d.core, is.windows, 0));
            if (is.key == ' ') continue;
            if (cats == 2) CHECK((at < 3) == (std::strchr("qwertasdfgzxcvb12345`\t", is.key) != nullptr));
            if (cats == 1) CHECK(at == (std::strchr("qwerasdfzxc1234`\t", is.key) ? 0 : std::strchr("tyughvbn567", is.key) ? 1 : 2));
        }
    }
}
/// An app that opens only what it was told about in time does not have to stop and open a picture for a cat, but for a press that
/// begins while the cat changes its pose.
static void foreseesItsPictures() {
    for (int seed : {1, 2, 3, 4, 94, 198}) { // with the last two a press comes just as the cats set out to lie down
        std::srand(unsigned(seed));
        Desk d{uint32_t(seed)};
        d.cats(7);
        std::set<int> open;
        size_t most = 0;
        float last = 0;
        int late = 0, crowded = 0, onTheWay = 0, shown = 0, still = 0;
        auto look = [&] {
            const float low = d.cat(0).low + d.cat(1).low + d.cat(2).low;
            still = low == last ? still + 1 : 0;
            crowded += still > 40 && open.size() > 90; // before the last frame
            last = low;
            for (auto &s : d.all()) {
                if (s.image < motion::small) continue; // open in no time
                shown++;
                if (!open.count(s.image)) (still > 40 ? late : onTheWay)++;
            }
            const int *images;
            const int n = nk_soon(d.core, &images);
            for (auto &s : d.all()) open.insert(s.image);
            open = std::set<int>(images, images + n);
            for (auto &s : d.all()) open.insert(s.image);
            most = std::max(most, open.size());
        };
        look();
        late = 0;
        double next = d.t;
        for (int i = 0; i < 3600; i++) {
            if (d.t >= next) d.down(std::rand() % 9), next += (std::rand() % 100 + 20) / (i / 600 % 2 ? 200. : 1200.);
            if (i % 5 == 0) nk_release_keys(d.core);
            d.step();
            look();
        }
        if (std::getenv("JERKS")) std::printf("seed %d: late %d, on the way %d of %d, crowded %d, most %zu\n", seed, late, onTheWay, shown, crowded, most);
        CHECK(late == 0 && onTheWay < shown / 200 && shown > 3600 && crowded < 5 && most < 250);
    }
}
static void scriptsType() {
    NkScript *s = nk_script("type 1 5 Hi\\n\nkeys 3 5 5\nprivate 6 7\ntype 6.2 5 secret\npet 9 ragdoll\n");
    Desk d;
    double from = d.t;
    auto until = [&](double t) { while (d.t - from < t) nk_script_play(s, d.core, d.t - from), d.step(0.02); };
    until(0.9);
    CHECK(d.count() == 0);
    until(2.5);
    CHECK(d.count() == 3);
    until(5.5);
    CHECK(d.count() == 13);
    until(8);
    CHECK(d.count() < 13 + 6); // some of "secret" fell in the password field
    CHECK(!d.shows("fx/heart.png"));
    until(9.1);
    CHECK(d.shows("fx/heart.png"));
    nk_script_free(s);
}
static void hasEveryWord() {
    for (int l = 0; l < NK_LANGUAGES; l++)
        for (int i = 0; i < NK_TEXTS; i++) CHECK(nk_text(l, i) != nullptr);
    CHECK(nk_language("ko-KR") == NK_KO && nk_language("ja") == NK_JA && nk_language("fr") == NK_EN);
}

/// All of them, or with "2 8" the third of eight parts, to run at the same time as the others.
int main(int count, char **is) {
    void (*const checks[])() = {
        countsEveryPress,
        onePressFromBeginningToEnd,
        answersBetweenFrames,
        aHeldKeyStaysDown,
        pressesInTheSameFrame,
        comesUpBetweenPressesOfOneKey,
        everyPressIsSeen,
        lateFramesLeaveNoPressOut,
        liesDownForFastTyping,
        liesDownAndSitsUpEvenly,
        pressesOnTheWay,
        clickTapsOnce,
        excitedAfterFiveFastSeconds,
        fallsAsleepInOrderAndWakesFast,
        blinks,
        yawns,
        looksAtThePointer,
        noHeadJerks<NK_CHEESE>,
        noHeadJerks<NK_RUSSIAN>,
        noHeadJerks<NK_RAGDOLL>,
        noHeadJerksHoweverOneTypes<0>,
        noHeadJerksHoweverOneTypes<1>,
        noHeadJerksHoweverOneTypes<2>,
        noHeadJerksHoweverOneTypes<3>,
        noHeadJerksHoweverOneTypes<4>,
        noHeadJerksHoweverOneTypes<5>,
        noHeadJerksHoweverOneTypes<6>,
        noHeadJerksHoweverOneTypes<7>,
        noHeadJerksWhenAPressTurnsThem<0>,
        noHeadJerksWhenAPressTurnsThem<1>,
        noHeadJerksWhenAPressTurnsThem<2>,
        noHeadJerksWhenAPressTurnsThem<3>,
        pettingMakesHeartsAndASound,
        choosesCats,
        othersComeInTheMiddleOfTyping,
        theCardShowsAPress,
        newDayStartsFromZero,
        staysOnScreen,
        passwordsMoveNothing,
        passwordsShutEveryEye,
        lettersPopUpAndAreGone,
        lettersNeverCoverEachOther,
        everyKeyHasItsPlace,
        foreseesItsPictures,
        scriptsType,
        hasEveryWord,
    };
    const int part = count > 2 ? std::atoi(is[1]) : 0, parts = count > 2 ? std::atoi(is[2]) : 1;
    for (int i = part; i < int(sizeof checks / sizeof *checks); i += parts) checks[i]();
    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
