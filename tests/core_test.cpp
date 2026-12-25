// Plain checks of the rules the cats follow. Build and run: ./tests/run.sh
#include "../core/keys.h"

// What motion_data.h is made of, as in core/neko.cpp.
struct Vec { float x, y; };
struct Placed { const char *picture; Vec at; };
enum { LEFT, RIGHT };
struct CatsKey { float upTo; int paw; Vec press, lean, letter; };
enum Layer {
    BASE, KEY1, KEY2, KEY3, FRONT, BODY, HEAD, CHIN, EYES, MOUTH,
    LEFT_ARM_LINE, LEFT_PAW_LINE, LEFT_ARM, LEFT_PAW, RIGHT_ARM_LINE, RIGHT_PAW_LINE, RIGHT_ARM, RIGHT_PAW, LAYERS
};
struct Posture { Vec lift; Layer order[LAYERS + 1]; };
struct Arm { bool turns; Vec at, follows, pull[NK_KEYS]; };
struct Look { Vec eyes; Arm arms[2]; Vec sparks[2]; };
struct Breed { Look looks[2]; Vec meet, feet[NK_KEYS]; };
#include "motion_data.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(x) \
    do { \
        if (!(x)) { failures++; std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x); } \
    } while (0)

struct Desk {
    NekoCore *core;
    double t = 100;
    explicit Desk(uint32_t seed = 3) : core(nk_create(seed)) {
        std::vector<uint8_t> solid(400 * 400, 255);
        for (int i = 0; i < nk_image_count(); i++) nk_set_image(core, i, 400, 400, solid.data(), 400);
        nk_tick(core, t);
    }
    ~Desk() { nk_destroy(core); }
    int step(double dt = 1 / 60.) { return nk_tick(core, t += dt); }
    void down(int key, const char *shows = nullptr) { nk_key(core, key, 1, shows); }
    void up(int key) { nk_key(core, key, 0, nullptr); }
    void tap(int key, const char *shows = nullptr) { down(key, shows), up(key); }
    int press(double dt = 1 / 60.) { return tap(int(typed++ * 2 % 3)), step(dt); } // a different key each time
    size_t typed = 0;
    static Vec placed(const std::string &path) {
        for (auto &p : motion::places)
            if (path == std::string(p.picture) + ".png") return p.at;
        return {0, 0};
    }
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
    NkSprite find(const std::string &path) {
        for (auto &s : all())
            if (s.image >= 0 && path == nk_image_path(s.image)) return s;
        return {};
    }
    static constexpr const char *names[] = {"cheese", "russian", "ragdoll"};
    std::string picture(const NkSprite &s) { return s.image >= 0 ? nk_image_path(s.image) : ""; }
    Vec square(int b = NK_CHEESE) { // where a cat has its own; every cat has a keyboard
        std::vector<NkSprite> bases;
        for (auto &s : all())
            if (picture(s) == "scene/keyboard/base.png") bases.push_back(s);
        size_t before = 0;
        for (int other : motion::fromLeft) {
            if (other == b) break;
            before += !pose(other).empty();
        }
        const NkSprite &s = bases[motion::step.y < 0 ? bases.size() - 1 - before : before];
        return {s.tx - placed("scene/keyboard/base.png").x, s.ty - placed("scene/keyboard/base.png").y};
    }
    /// Where a point of a cat's square is that belongs to one of its pictures. Of two that are the same, `second` is the later one.
    Vec moved(int b, const std::string &path, Vec p, bool second = false) {
        const Vec at = placed(path), home = square(b);
        std::vector<Vec> found;
        for (auto &s : all())
            if (picture(s) == path) found.push_back({s.a * (p.x - at.x) + s.c * (p.y - at.y) + s.tx - home.x, s.b * (p.x - at.x) + s.d * (p.y - at.y) + s.ty - home.y});
        auto far = [&](Vec v) { return std::hypot(v.x - p.x, v.y - p.y); };
        if (path.find("/keyboard/") != std::string::npos) // a neighbour's is further away
            std::sort(found.begin(), found.end(), [&](Vec x, Vec y) { return far(x) < far(y); });
        return found.size() > size_t(second) ? found[second] : Vec{-1, -1};
    }
    std::string of(int b, const std::string &piece) { return std::string("scene/") + names[b] + "/" + piece + ".png"; }
    std::string pose(int b = NK_CHEESE) {
        for (const char *pose : {"sit", "lie"})
            if (shows(std::string("scene/") + names[b] + "/" + pose + "/body.png")) return pose;
        return "";
    }
    Vec eyes(int b = NK_CHEESE) { return moved(b, of(b, pose(b) + "/head"), motion::cats[b].looks[pose(b) == "lie"].eyes); }
    bool asleep(int b) { // the chin is down
        return pose(b) == "lie" && eyes(b).y > motion::cats[b].looks[1].eyes.y + motion::nod.y - 2 && shows(of(b, "lie/eyes_blink"));
    }
    float depth(int key, int b = NK_CHEESE) { // 0 up, 1 all the way down
        const Vec press = motion::keys[key].press, now = moved(b, "scene/keyboard/key" + std::to_string(key + 1) + ".png", {0, 0});
        return (now.x * press.x + now.y * press.y) / (press.x * press.x + press.y * press.y);
    }
    std::string keys(int b = NK_CHEESE) { // v is down, - on its way
        std::string all_;
        for (int k = 0; k < NK_KEYS; k++) all_ += depth(k, b) > 0.99f ? 'v' : depth(k, b) > 0.01f ? '-' : '.';
        return all_;
    }
    /// A point of one of the two arms or paws, as they are drawn one after the other.
    Vec limb(const char *piece, int paw, Vec p, int b = NK_CHEESE) {
        const Layer *l = motion::postures[pose(b) == "lie"].order;
        while (*l != LEFT_PAW && *l != RIGHT_PAW) l++;
        return moved(b, of(b, piece), p, (*l == LEFT_PAW) != (paw == LEFT));
    }
    Vec sole(int paw, int b = NK_CHEESE) { return limb("paw", paw, motion::sole, b); }
    std::string paws(int b = NK_CHEESE) { // "1v 3.": the left one has key 1 down, the right one rests on key 3; ^ is in the air
        std::string all_;
        for (int paw : {LEFT, RIGHT}) {
            const Vec at = sole(paw, b), lift = motion::postures[pose(b) == "lie"].lift;
            std::string here = "?";
            for (int k = 0; k < NK_KEYS; k++) {
                const CatsKey &key = motion::keys[k];
                const Vec foot = motion::cats[b].feet[k], v{at.x - foot.x, at.y - foot.y};
                auto along = [&](Vec way) { // how far it is on this way, or -1 when it is beside it
                    float d = (v.x * way.x + v.y * way.y) / (way.x * way.x + way.y * way.y);
                    return d < -0.01f || d > 1.01f || std::hypot(v.x - d * way.x, v.y - d * way.y) > 0.5f ? -1 : d;
                };
                if (key.paw != paw) continue;
                if (along(key.press) >= 0) here = std::to_string(k + 1) + (along(key.press) > 0.99f ? 'v' : along(key.press) > 0.01f ? '-' : '.');
                else if (along(lift) >= 0) here = std::to_string(k + 1) + '^';
            }
            all_ += (paw == LEFT ? "" : " ") + here;
        }
        return all_;
    }
    void type(double perSecond, double seconds) {
        for (double e = t + seconds; t < e - 1e-6; step())
            if (t >= next - 1e-6) tap(int(typed++ * 2 % 3)), next = std::max(t, next) + 1 / perSecond;
    }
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
    for (int i = 0; i < 100; i++) d.press(0.05);
    CHECK(d.count() == 100);
    d.tap(0), d.tap(2); // two keys within one tick
    d.step();
    CHECK(d.count() == 102);
    d.tap(NK_KEY_NONE); // a volume key
    nk_click(d.core);   // the mouse is never counted
    d.step();
    CHECK(d.count() == 102);
}
static void someoneHoldingAKeyIsThere() {
    Desk d;
    d.down(0);
    d.rest(500);
    CHECK(d.count() == 1 && !d.asleep(NK_RAGDOLL) && d.pose() == "sit" && d.paws() == "1v 3." && d.keys() == "v..");
    nk_release_keys(d.core);
    d.rest(130);
    CHECK(d.asleep(NK_RAGDOLL) && d.pose() == "sit" && d.paws() == "1. 3." && d.keys() == "...");
}
static void pressesInTheSameFrame() {
    for (const char *pose : {"sit", "lie"}) {
        Desk d;
        nk_set_cats(d.core, 1);
        if (*pose == 'l') d.type(8, 2), d.rest(0.6);
        d.step();
        std::string right = d.paws().substr(3);
        CHECK(d.pose() == pose && d.keys() == "..." && d.paws()[1] == '.');
        d.tap(0);
        CHECK(d.step() == NK_LIVELY);
        CHECK(d.keys() == "-.." && d.depth(0) > 0.3f && d.paws() == "1- " + right); // in the very next picture
        int down = 0, high = 0, all = 1;
        for (d.step(); d.keys() == "v.."; d.step(), all++) {
            down++;
            CHECK(d.paws() == "1v " + right);
        }
        CHECK(down >= (*pose == 's' ? 8 : 4) && down < 12);
        for (; d.paws() != "1. " + right && all < 60; d.step(), all++) {
            high += d.paws()[1] == '^';
            CHECK(d.paws().substr(3) == right);
        }
        CHECK(high > 5 && all <= 30); // still again within half a second
        d.rest(0.1);
        CHECK(d.paws() == "1. " + right && d.keys() == "..." && d.pose() == pose);
    }
}
static void comesUpBetweenPressesOfOneKey() {
    Desk d;
    nk_set_cats(d.core, 1);
    d.tap(2);
    for (int i = 0; i < 4; i++) d.step();
    CHECK(d.keys() == "..v");
    d.tap(2);
    d.step();
    CHECK(d.keys() == "...");
    d.step(), d.step();
    CHECK(d.keys() == "..v" && d.paws() == "1. 3v");
    d.down(0);
    d.rest(1);
    for (int i = 0; i < 10; i++) { // a key that is held is held on after every press beside it
        d.tap(0), d.step();
        CHECK(d.keys() == "...");
        for (int k = 0; k < 6; k++) d.step();
        CHECK(d.keys() == "v..");
    }
}
static void pawsShareTheKeys() {
    Desk d;
    nk_set_cats(d.core, 1);
    auto after = [&](int key, int frames) { d.tap(key); for (int i = 0; i < frames; i++) d.step(); return d.paws() + " " + d.keys(); };
    CHECK(after(0, 3) == "1v 3. v..");
    CHECK(after(1, 2) == "1v 2v vv.");
    d.step();
    CHECK(after(2, 1).substr(0, 3) == "1v " && d.depth(2) > 0.3f && d.depth(1) < 0.6f); // the right paw has both of the others
    d.step();
    CHECK(d.paws() == "1v 3v" && d.keys() == "v.v");
    d.rest(2);
    d.tap(1), d.tap(2); // too quick for one paw, but every press is seen
    d.step(), d.step();
    CHECK(d.keys() == ".v.");
    d.step(), d.step();
    CHECK(d.keys() == "..v");
    d.rest(3);
    CHECK(d.paws() == "1. 3.");
    d.tap(1), d.rest(1);
    CHECK(d.paws() == "1. 2."); // it stays where it was
    d.down(0);                  // held, as shift is
    d.rest(2);
    CHECK(d.pose() + d.paws() == "sit1v 2.");
    d.up(0);
    d.rest(0.5);
    CHECK(d.paws() == "1. 2." && d.keys() == "...");
}
static void pawsNeverLeaveTheKeyTheyPress() {
    for (double rate : {1.5, 5., 9., 15.}) {
        Desk d;
        nk_set_cats(d.core, 1);
        const int words[] = {0, 2, 1, 1, 0, 0, 2, 2, 1, 2, 0, 1};
        double next = d.t, last = 0;
        int presses = 0, seen[NK_KEYS] = {}, sent[NK_KEYS] = {};
        bool up[NK_KEYS] = {true, true, true};
        Vec before[2] = {d.sole(LEFT), d.sole(RIGHT)};
        const Vec *feet = motion::cats[NK_CHEESE].feet;
        const double apart = std::hypot(feet[2].x - feet[1].x, feet[2].y - feet[1].y);
        for (int i = 0; i < 600 || d.t < last + 0.5; i++) {
            if (i < 600 && d.t >= next - 1e-6) d.tap(words[presses % 12]), sent[words[presses++ % 12]]++, next += 1 / rate, last = d.t;
            d.step();
            for (int k = 0; k < NK_KEYS; k++) {
                const Vec foot = feet[k];
                float deep = d.depth(k), near = 1e9f;
                CHECK(deep > -0.001f && deep < 1.001f);
                if (up[k] && deep > 0.9f) seen[k]++, up[k] = false;
                if (deep < 0.7f) up[k] = true;
                for (int paw : {LEFT, RIGHT}) { // a key that is all the way down has a paw on it, not above and not inside
                    Vec at = d.sole(paw);
                    near = std::min(near, std::hypot(at.x - foot.x - motion::keys[k].press.x * deep, at.y - foot.y - motion::keys[k].press.y * deep));
                }
                if (deep > 0.99f) CHECK(near < 0.5f);
            }
            for (int paw : {LEFT, RIGHT}) {
                Vec at = d.sole(paw);
                CHECK(std::hypot(at.x - before[paw].x, at.y - before[paw].y) < apart); // it never jumps over
                if (paw == LEFT) CHECK(std::fabs(at.x - before[paw].x) < 8); // it has a single key
                before[paw] = at;
            }
        }
        for (int k = 0; k < NK_KEYS; k++) CHECK(seen[k] == sent[k]);
        CHECK(d.keys() == "..." && d.paws().find('^') == std::string::npos); // still again half a second after the last
    }
}
static void liesDownForFastTyping() {
    struct { double rate; int changes; } steady[] = {{1, 0}, {2, 0}, {3, 0}, {4, 1}, {6, 1}, {10, 1}, {15, 1}};
    for (auto [rate, changes] : steady) {
        Desk d;
        nk_set_cats(d.core, 1);
        int seen = 0;
        std::string last = "sit";
        for (int i = 0; i < 100; i++) {
            d.type(rate, 0.1);
            if (d.pose() != last) seen++, last = d.pose();
        }
        CHECK(seen == changes);
        d.rest(3);
        CHECK(d.pose() == "sit"); // and up again when it is over
    }
    Desk d;
    nk_set_cats(d.core, 1);
    int seen = 0;
    std::string last = "sit";
    for (int i = 0; i < 440; i++) { // faster and faster, then slower and slower
        d.type(1 + 9 * std::max(0., std::sin(3.14159 * i / 400)), 0.1);
        if (d.pose() != last) seen++, last = d.pose();
    }
    CHECK(seen == 2);
}
static void changesWithoutAJump() {
    Desk d;
    nk_set_cats(d.core, 1);
    d.step();
    const float sits = motion::cats[NK_CHEESE].looks[0].eyes.y, lies = motion::cats[NK_CHEESE].looks[1].eyes.y;
    std::vector<float> way{d.eyes().y};
    std::string poses = d.pose();
    auto step = [&] {
        d.step();
        way.push_back(d.eyes().y);
        if (poses.substr(poses.rfind(' ') + 1) != d.pose()) poses += " " + d.pose();
    };
    auto even = [&] { // no step is more than twice as far as those around it
        for (size_t i = 2; i + 1 < way.size(); i++) {
            float before = std::fabs(way[i - 1] - way[i - 2]), now = std::fabs(way[i] - way[i - 1]), after = std::fabs(way[i + 1] - way[i]);
            if (now > 3) CHECK(now <= before + after + 0.01f);
            CHECK(now < 32);
        }
        way.clear();
    };
    int during = 0;
    for (int i = 0; i < 60; i++) {
        if (i % 7 == 0) d.tap(i / 7 % 3, "A");
        step();
        if (i % 7) continue;
        float y = d.eyes().y;
        during += y > sits + 20 && y < lies - 3;
        CHECK(d.depth(i / 7 % 3) > 0.3f && !d.letters().empty()); // the key answers at once, whatever the cat is doing
    }
    CHECK(poses == "sit lie" && during > 0 && std::fabs(d.eyes().y - lies) < 5);
    even();
    d.rest(1.6);
    for (int i = 0; i < 90; i++) step();
    CHECK(poses == "sit lie sit" && std::fabs(d.eyes().y - sits) < 5);
    even();
    // Typing sets in again half way up.
    d.type(8, 1), d.rest(1.6);
    while (d.eyes().y > (sits + lies) / 2) step();
    for (int i = 0; i < 90; i++) {
        if (i % 12 == 0) d.tap(0);
        step();
        if (i % 12 == 0) CHECK(d.depth(0) > 0.3f);
    }
    CHECK(d.pose() == "lie");
    for (size_t i = 1; i < way.size(); i++) CHECK(std::fabs(way[i] - way[i - 1]) < 32);
    way.clear();
    // On its way to sleep as well, and up again.
    d.rest(237);
    bool slept = false;
    for (int i = 0; i < 600; i++) {
        if (i == 540) d.tap(0);
        step();
        slept = slept || d.asleep(NK_CHEESE);
    }
    CHECK(slept && !d.asleep(NK_CHEESE));
    for (size_t i = 1; i < way.size(); i++) CHECK(std::fabs(way[i] - way[i - 1]) < 32);
    // Nor does it when typing cuts a yawn short.
    d.rest(19);
    while (!d.shows("scene/cheese/sit/mouth_joy.png")) d.step();
    for (int i = 0; i < 25; i++) d.step();
    float last = d.eyes().y;
    d.tap(0);
    for (int i = 0; i < 30; i++) {
        d.step();
        CHECK(std::fabs(d.eyes().y - last) < 5);
        last = d.eyes().y;
    }
}
static void armsReachFromThePawToTheShoulder() {
    const Vec top = motion::shoulder, bottom = motion::sole;
    for (int b = 0; b < NK_BREEDS; b++) {
        Desk d;
        nk_set_cats(d.core, 1 << b);
        for (int i = 0; i < 700; i++) {
            if (i % (i < 200 ? 30 : i < 450 ? 7 : 35) == 0 && i < 650) d.tap(i % 3);
            d.step();
            const std::string pose = d.pose(b), paws = d.paws(b);
            for (int paw : {LEFT, RIGHT}) {
                Vec sole = d.sole(paw, b), ankle = d.limb("arm", paw, bottom, b), end = d.limb("arm", paw, top, b), beside = d.limb("arm", paw, {bottom.x + 10, bottom.y}, b);
                const Arm &arm = motion::cats[b].looks[pose == "lie"].arms[paw];
                if (arm.turns) { // it goes along with the body, and with the paw from the one key to the other
                    const Vec with = d.moved(b, d.of(b, pose + "/body"), arm.at), one = arm.pull[paw == LEFT ? 0 : 1], other = arm.pull[paw == LEFT ? 0 : 2];
                    const Vec pull{end.x - arm.at.x - (with.x - arm.at.x) * arm.follows.x, end.y - arm.at.y - (with.y - arm.at.y) * arm.follows.y};
                    const double way = std::hypot(one.x - other.x, one.y - other.y), detour = std::hypot(pull.x - one.x, pull.y - one.y) + std::hypot(pull.x - other.x, pull.y - other.y) - way;
                    CHECK(detour < 0.2);
                    const char key = paws[paw == LEFT ? 0 : paws.find(' ') + 1]; // it is on this one
                    if (key != '?') CHECK(std::hypot(pull.x - arm.pull[key - '1'].x, pull.y - arm.pull[key - '1'].y) < 0.1f);
                } else CHECK(std::hypot(end.x - ankle.x - arm.at.x, end.y - ankle.y - arm.at.y) < 0.1f);
                CHECK(std::hypot(ankle.x - sole.x - motion::ankle.x, ankle.y - sole.y - motion::ankle.y) < 0.1f);
                CHECK(std::fabs(std::hypot(beside.x - ankle.x, beside.y - ankle.y) - 10) < 0.01f); // as thick as ever
                Vec line = d.limb("arm_line", paw, top, b);
                CHECK(std::hypot(line.x - end.x, line.y - end.y) < 0.1f);
            }
        }
    }
}
static void headAndShouldersGoWithThePaws() {
    for (int b = 0; b < NK_BREEDS; b++)
        for (int k = 0; k < NK_KEYS; k++) {
            Desk still, d; // they breathe at the same time
            for (Desk *one : {&still, &d}) nk_set_cats(one->core, 1 << b);
            d.down(k);
            for (int i = 0; i < 40; i++) d.step(), still.step();
            const CatsKey &key = motion::keys[k];
            const std::string body = d.of(b, "sit/body");
            const Vec neck{motion::stands.x, motion::neck}, foot = d.moved(b, body, motion::stands);
            auto goes = [&](Vec from, Vec to) { return std::hypot(to.x - from.x - key.lean.x, to.y - from.y - key.lean.y - motion::dip) < 0.1f; };
            CHECK(goes(still.eyes(b), d.eyes(b)));
            CHECK(goes(still.moved(b, body, neck), d.moved(b, body, neck)));
            CHECK(std::hypot(foot.x - motion::stands.x, foot.y - motion::stands.y) < 0.1f); // it leans and gives way, but stands
            for (int paw : {LEFT, RIGHT}) {
                const Arm &arm = motion::cats[b].looks[0].arms[paw];
                const Vec with = d.moved(b, body, arm.at), end = d.limb("arm", paw, motion::shoulder, b), pull = arm.pull[key.paw == paw ? k : paw == LEFT ? 0 : NK_KEYS - 1];
                CHECK(std::hypot(end.x - arm.at.x - (with.x - arm.at.x) * arm.follows.x - pull.x, end.y - arm.at.y - (with.y - arm.at.y) * arm.follows.y - pull.y) < 0.1f);
            }
        }
}
static void lettersComeUpInFrontOfTheMiddleOne() {
    for (int mask : {1, 7, 1 << motion::fromLeft[0] | 1 << motion::fromLeft[2]})
        for (int k = 0; k < NK_KEYS; k++) {
            Desk d;
            nk_set_cats(d.core, mask);
            d.tap(k, "A");
            for (int i = 0; i < 15; i++) d.step();
            const Vec home = d.square(mask == 1 ? NK_CHEESE : motion::fromLeft[mask == 7]), at = motion::keys[k].letter; // of two it is the left one
            const NkSprite cap = d.find("scene/keyboard/letter.png"); // its middle:
            const float x = cap.a * 200 + cap.c * 200 + cap.tx - home.x, y = cap.b * 200 + cap.d * 200 + cap.ty - home.y;
            CHECK(d.letters() == "A" && std::fabs(x - at.x) < 1 && std::fabs(y - at.y) <= motion::rise);
        }
}
static void drawsInTheOrderOfTheFile() {
    for (const char *pose : {"sit", "lie", "sit, on its way"}) {
        Desk d;
        nk_set_cats(d.core, 1);
        *pose == 'l' ? d.type(8, 2) : d.rest(0.1);
        const bool changes = std::strlen(pose) > 3;
        if (changes) {
            d.type(8, 2);
            while (d.pose() == "lie") d.step(); // up again: the first of the sitting pictures
        }
        const char *pieces[LAYERS] = {"base", "key1", "key2", "key3", "front", "body", "head", "chin", "eyes", "mouth",
                                      "arm_line", "paw_line", "arm.", "paw.", "arm_line", "paw_line", "arm.", "paw."};
        std::string want, is;
        for (const Layer *l = motion::postures[*pose == 'l'].order; *l != LAYERS; l++)
            if (*l != CHIN || changes) want += std::string(" ") + pieces[*l];
        for (auto &s : d.all())
            for (int i = 0; i <= LEFT_PAW; i++)
                if (d.picture(s).find(std::string("/") + pieces[i]) != std::string::npos) is += std::string(" ") + pieces[i];
        CHECK(d.pose() == std::string(pose, 3) && is == want);
    }
}
static void nobodyJumpsAside() {
    Desk d;
    Vec last[NK_BREEDS];
    for (int b = 0; b < NK_BREEDS; b++) last[b] = d.eyes(b);
    for (int i = 0; i < 400; i++) { // all three lie down, sit up and begin to lie down again
        if (i < 60 ? i % 7 == 0 : i > 220 && i % 7 == 0) d.tap(0);
        d.step();
        for (int b = 0; b < NK_BREEDS; b++) {
            Vec now = d.eyes(b);
            CHECK(std::fabs(now.x - last[b].x) < 9 && std::fabs(now.y - last[b].y) < 32);
            last[b] = now;
        }
    }
}
static void keepsItsFaceAtOneSpeed() {
    for (double rate : {2., 2.2, 2.4, 3., 5.}) { // it lies down for fast typing, which then goes on like this
        Desk d;
        nk_set_cats(d.core, 1);
        d.type(8, 2);
        int changes = 0;
        bool smiled = d.shows("scene/cheese/lie/mouth_joy.png");
        for (int i = 0; i < 100; i++) {
            d.type(rate, 0.1);
            CHECK(d.pose() == "lie");
            bool smiles = d.shows("scene/cheese/lie/mouth_joy.png");
            changes += smiles != smiled;
            smiled = smiles;
        }
        CHECK(changes <= 1);
    }
    Desk d;
    nk_set_cats(d.core, 1);
    d.type(8, 2);
    int after = 0;
    for (; d.pose() == "lie" && after < 300; after++) d.step();
    CHECK(after > 1.6 * 60 && after < 2.3 * 60); // below two a second for almost a second, and then the way up
}
static void clickTapsOnce() {
    Desk d;
    nk_set_cats(d.core, 1);
    nk_click(d.core);
    for (int i = 0; i < 3; i++) d.step();
    CHECK(d.paws() == "1. 3v" && d.keys() == "..v" && d.letters().empty());
    d.rest(1);
    CHECK(d.paws() == "1. 3.");
    for (int i = 0; i < 20; i++) nk_click(d.core), d.rest(0.1);
    CHECK(d.pose() == "sit"); // however many: it is not typing
    d.tap(1), d.rest(1);
    nk_click(d.core);
    for (int i = 0; i < 3; i++) d.step();
    CHECK(d.paws() == "1. 2v" && d.keys() == ".v."); // wherever the right paw is
    nk_set_cats(d.core, 1 << NK_RAGDOLL | 1);
    d.rest(130);
    CHECK(d.asleep(NK_RAGDOLL));
    nk_click(d.core);
    d.rest(1);
    CHECK(d.asleep(NK_RAGDOLL)); // only typing wakes them
}
static void neighboursFollowAFrameApart() {
    Desk d;
    d.tap(0);
    for (const char *now : {"-.. ... ...", "v.. -.. ...", "v.. v.. -..", "v.. v.. v.."}) {
        d.step();
        CHECK(d.keys(0) + " " + d.keys(1) + " " + d.keys(2) == now);
    }
    d.rest(2);
    int lay[3] = {};
    for (int i = 0; i < 120; i++) { // they lie down three frames apart
        if (i % 8 == 0) d.tap(0);
        d.step();
        for (int b = 0; b < 3; b++)
            if (!lay[b] && d.pose(b) == "lie") lay[b] = i;
    }
    CHECK(lay[0] > 0 && lay[1] == lay[0] + 3 && lay[2] == lay[0] + 6);
    nk_set_cats(d.core, 1 << NK_RAGDOLL); // alone there is nobody to wait for
    d.rest(3);
    d.tap(2);
    d.step();
    CHECK(d.keys(NK_RAGDOLL) == "..-");
}
static void onlyTheBodyMovesAndSoonStops() {
    Desk d;
    nk_set_cats(d.core, 1);
    d.type(10, 2);
    NkSprite base = d.find("scene/keyboard/base.png");
    float highest = 1e9f, lowest = -1e9f, jump = 0, last = d.eyes().y;
    for (int i = 0; i < 600; i++) { // ten a second
        if (i % 6 == 0) d.press();
        else d.step();
        for (const char *name : {"scene/keyboard/base.png", "scene/keyboard/front.png"}) {
            NkSprite now = d.find(name);
            CHECK(now.a == 1 && now.d == 1 && (now.image != base.image || (now.tx == base.tx && now.ty == base.ty)));
        }
        float y = d.eyes().y;
        highest = std::min(highest, y);
        lowest = std::max(lowest, y);
        jump = std::max(jump, std::fabs(y - last));
        last = y;
    }
    CHECK(lowest - highest > 0.5f && lowest - highest < 6 && jump < 1); // the head follows the keys, but does not shake
    for (int i = 0; i < 900; i++) d.press(1 / 15.); // 15 a second for a minute
    for (int i = 0; i < 30; i++) d.step();
    CHECK(d.pose() == "lie" && d.keys() == "..." && d.paws().find('^') == std::string::npos);
    int state = NK_LIVELY;
    for (int i = 0; i < 240; i++) state = d.step(); // it sits up after two seconds
    CHECK(state == NK_SLOW && d.pose() == "sit");
}
static void looksAtThePointer() {
    Desk d;
    nk_set_cats(d.core, 1);
    auto eyes = [&] { // on the face, whatever the body does
        NkSprite e = d.find("scene/cheese/sit/eyes_open.png"), b = d.find("scene/cheese/sit/head.png");
        const Vec on = d.placed("scene/cheese/sit/eyes_open.png"), head = d.placed("scene/cheese/sit/head.png");
        if (e.image) CHECK(std::fabs(e.ty - b.ty - on.y + head.y) <= motion::gaze.y + 0.1f);
        return e.image ? e.tx - b.tx : 0;
    };
    d.rest(1);
    float ahead = eyes(), last = ahead, jump = 0;
    nk_pointer(d.core, 5000, 300);
    CHECK(d.step() == NK_LIVELY);
    for (int i = 0; i < 60; i++) {
        d.step();
        if (!d.shows("scene/cheese/sit/eyes_open.png")) continue; // a blink
        jump = std::max(jump, std::fabs(eyes() - last));
        last = eyes();
    }
    CHECK(last > ahead + 3 && last < ahead + 8 && jump < 2.5f);
    nk_pointer(d.core, -5000, 300);
    for (int i = 0; i < 90; i++) d.step();
    CHECK(eyes() < ahead - 3 || !d.shows("scene/cheese/sit/eyes_open.png"));
}
static void excitedAfterFiveFastSeconds() {
    Desk d;
    d.type(10, 1.2);
    CHECK(d.shows("scene/russian/lie/eyes_open.png") || d.shows("scene/russian/lie/eyes_blink.png"));
    d.type(10, 2.8);
    CHECK(!d.shows("fx/sparkle.png") && d.shows("scene/russian/lie/eyes_joy.png") && d.shows("scene/russian/lie/mouth_joy.png"));
    d.type(10, 1.5);
    CHECK(d.times("fx/sparkle.png") == 6); // two for each of them
    for (auto &s : d.all()) // beside their ears, not over their faces
        for (int b = 0; b < 3; b++) {
            const Vec eyes = motion::cats[b].looks[1].eyes, home = d.square(b), at{home.x, home.y};
            if (d.picture(s) == "fx/sparkle.png") CHECK(std::hypot(s.tx + 200 * s.a - at.x - eyes.x, s.ty + 200 * s.d - at.y - eyes.y) > 70);
        }
    d.rest(1.1);
    CHECK(d.shows("scene/russian/lie/eyes_open.png") || d.shows("scene/russian/lie/eyes_blink.png"));
}
static void fallsAsleepInOrderAndWakesFast() {
    Desk d;
    d.rest(119);
    CHECK(d.pose(NK_RAGDOLL) == "sit");
    d.rest(2);
    CHECK(d.pose(NK_RAGDOLL) == "lie" && !d.asleep(NK_RAGDOLL) && d.shows("scene/ragdoll/lie/eyes_blink.png")); // first it lies down, then the chin goes down
    d.rest(10);
    CHECK(d.asleep(NK_RAGDOLL) && d.pose(NK_CHEESE) == "sit" && nk_purring(d.core));
    d.rest(120);
    CHECK(d.asleep(NK_CHEESE) && d.pose(NK_RUSSIAN) == "sit");
    d.rest(120);
    CHECK(d.asleep(NK_RUSSIAN));
    d.tap(0);
    CHECK(d.step() == NK_LIVELY);
    CHECK(d.keys() == "-.."); // the press is seen at once, even now
    for (int i = 0; i < 35; i++) d.step();
    for (int b = 0; b < NK_BREEDS; b++) CHECK(d.pose(b) == "sit" && std::fabs(d.eyes(b).y - motion::cats[b].looks[0].eyes.y) < 6);
    CHECK(d.shows("scene/russian/sit/eyes_open.png") || d.shows("scene/cheese/sit/eyes_open.png"));
}
static void yawnsWhileResting() {
    Desk d;
    bool yawned = false;
    for (int i = 0; i < 60 * 19; i++) { d.step(); CHECK(!d.shows("scene/cheese/sit/mouth_joy.png")); }
    for (int i = 0; i < 60 * 40; i++) d.step(), yawned = yawned || d.shows("scene/cheese/sit/mouth_joy.png") || d.shows("scene/russian/sit/mouth_joy.png") || d.shows("scene/ragdoll/sit/mouth_joy.png");
    CHECK(yawned);
}
static void pettingMakesHeartsAndASound() {
    Desk d;
    CHECK(nk_next_sound(d.core) == nullptr);
    nk_pet(d.core, NK_RUSSIAN);
    d.step();
    CHECK(d.shows("fx/heart.png") && d.shows("scene/russian/sit/eyes_joy.png"));
    const char *s = nk_next_sound(d.core);
    CHECK(s && std::strstr(s, "russian"));
}
static void choosesCats() {
    for (int mask = 1; mask < 8; mask++) {
        Desk d;
        nk_set_cats(d.core, mask);
        d.press();
        const char *names[] = {"cheese", "russian", "ragdoll"};
        int here = 0;
        for (int b = 0; b < 3; b++) {
            here += mask >> b & 1;
            CHECK(d.shows(std::string("scene/") + names[b] + "/sit/body.png") == bool(mask >> b & 1));
        }
        CHECK(d.times("scene/keyboard/base.png") == here); // a keyboard for each
        NkRect c = nk_content(d.core);
        CHECK(c.x >= 0 && c.y >= 0 && c.h >= 400 && c.w >= 400 + float(here - 1) * motion::step.x);
    }
}
static void theCardShowsAPress() {
    Desk d;
    nk_set_cats(d.core, 1);
    nk_pose_for_card(d.core);
    CHECK(d.keys(0) + d.keys(1) + d.keys(2) == "...v....." && d.paws(NK_RUSSIAN) == "1v 3.");
    for (const char *name : Desk::names) CHECK(d.shows(std::string("scene/") + name + "/sit/mouth_joy.png"));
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
    d.down(0);
    nk_set_private(d.core, 1);
    for (int i = 0; i < 60; i++) {
        d.press();
        nk_click(d.core);
        CHECK(d.pose() == "sit" && d.paws() == "1. 3." && d.keys() == "..." && d.shows("scene/cheese/sit/eyes_blink.png") && !d.shows("scene/cheese/sit/eyes_open.png"));
    }
    CHECK(d.count() == 0);
    d.rest(60);
    CHECK(d.shows("scene/russian/sit/eyes_blink.png") && !d.shows("scene/russian/sit/mouth_joy.png")); // no yawns meanwhile
    nk_set_private(d.core, 0);
    d.press();
    CHECK(d.count() == 1);
    d.type(8, 2);
    CHECK(d.pose() == "lie");
    nk_set_private(d.core, 1);
    d.rest(500);
    CHECK(d.pose() == "lie" && !d.asleep(NK_CHEESE) && d.shows("scene/cheese/lie/eyes_blink.png")); // it stays as it is
    nk_set_private(d.core, 0);
    d.rest(3);
    CHECK(!d.pose().empty());
}
static void passwordsShutEveryEye() {
    auto open = [](Desk &d) {
        for (auto &s : d.all())
            for (const char *name : {"/eyes_open", "/eyes_joy"})
                if (s.image >= 0 && std::strstr(nk_image_path(s.image), name)) return true;
        return false;
    };
    // Whatever the three are doing at the moment: about to lie down, on the way, just lying, about to sit up, on the way.
    for (int later = 0; later < 200; later += 3) {
        Desk d;
        for (int i = 0; i < 34; i++) i % 8 ? d.step() : (d.tap(0), d.step()); // just enough for the first of them
        for (int i = 0; i < later; i++) d.step();
        Vec last[NK_BREEDS];
        for (int b = 0; b < NK_BREEDS; b++) last[b] = d.eyes(b);
        nk_set_private(d.core, 1);
        for (int i = 0; i < 60; i++) {
            d.step();
            CHECK(!open(d));
            for (int b = 0; b < NK_BREEDS; b++) {
                CHECK(std::fabs(d.eyes(b).y - last[b].y) < 32);
                last[b] = d.eyes(b);
            }
        }
        d.rest(5);
        nk_set_private(d.core, 0);
        std::string poses;
        for (int i = 0; i < 90; i++) {
            d.step();
            if (poses.substr(poses.rfind(' ') + 1) != d.pose()) poses += " " + d.pose();
        }
        CHECK(poses == " sit" || poses == " lie sit"); // nobody lies down for what was typed before
    }
    // Presses on their way to the neighbours, and keys that are let go meanwhile.
    Desk d;
    auto down = [&] {
        int n = 0;
        for (int b = 0; b < NK_BREEDS; b++)
            for (int k = 0; k < NK_KEYS; k++) n += d.depth(k, b) > 0;
        return n;
    };
    d.down(0), d.step();
    CHECK(down() == 1);
    nk_set_private(d.core, 1);
    d.step(), d.step();
    CHECK(down() == 1); // no other key goes down
    d.up(0), d.rest(1);
    CHECK(down() == 0);
    nk_set_private(d.core, 0);
    d.tap(0), d.rest(1);
    CHECK(down() == 0);
    // And presses that wait for a paw.
    nk_set_cats(d.core, 1);
    d.tap(1), d.tap(2), d.tap(1), d.step();
    nk_set_private(d.core, 1);
    for (int i = 0; i < 60; i++) {
        d.step();
        CHECK(d.depth(2) == 0);
    }
    CHECK(d.keys() == "...");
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
    CHECK(std::fabs(size("A") - 0.55f) < 0.25f);
    for (int i = 0; i < 12; i++) d.step();
    CHECK(std::fabs(size("A") - 1) < 0.01f);
    d.tap(0, "B"), d.tap(2, "C"), nk_tick(d.core, d.t);
    CHECK(d.letters() == "BC" && size("B") == 0.85f && size("C") == 0.55f); // it takes the place of the one that was there
    for (int i = 0; i < 60; i++) { d.tap(i % 3, "A"), d.step(); CHECK(d.letters().size() <= 3); }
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
    CHECK(spotForMac(0x32, NK_JIS) == AT_Q && spotForMac(0x2A, NK_JIS) == AT_L && spotForMac(0x2A, NK_ISO) == AT_L);
    CHECK(spotForMac(0x66, NK_JIS) == AT_PAW && spotForMac(0x68, NK_JIS) == AT_PAW_R); // eisu, kana
    CHECK(spotForMac(0x5D, NK_JIS) == AT_P && spotForMac(0x5E, NK_JIS) == AT_DOT);     // yen, underscore
    CHECK(spotForWindows(0x56, 0) == AT_Z && spotForWindows(0x7D, 0) == AT_P && spotForWindows(0x73, 0) == AT_DOT);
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
    // Left, middle and right, whatever the row.
    for (char c : std::string("qwerasdfzxc12345\t`")) CHECK(catsKeyAt(kColumn[spotForCharacter(c)]) == (c == '5' ? 1 : 0));
    for (char c : std::string("tyughvbn67 ")) CHECK(catsKeyAt(kColumn[spotForCharacter(c)]) == 1);
    for (char c : std::string("iopjklm,.;'[]\\890-=/\n\b")) CHECK(catsKeyAt(kColumn[spotForCharacter(c)]) == 2);
    CHECK(nk_key_for_mac(0x38, NK_ANSI) == 0 && nk_key_for_mac(0x3C, NK_ANSI) == 2 && nk_key_for_mac(0x7B, NK_ANSI) == 2); // shifts, an arrow
    CHECK(nk_key_for_mac(0x48, NK_ANSI) == NK_KEY_NONE && nk_key_for_windows(0x30, 1) == NK_KEY_NONE);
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

int main() {
    countsEveryPress();
    someoneHoldingAKeyIsThere();
    pressesInTheSameFrame();
    comesUpBetweenPressesOfOneKey();
    pawsShareTheKeys();
    liesDownForFastTyping();
    changesWithoutAJump();
    pawsNeverLeaveTheKeyTheyPress();
    armsReachFromThePawToTheShoulder();
    headAndShouldersGoWithThePaws();
    lettersComeUpInFrontOfTheMiddleOne();
    drawsInTheOrderOfTheFile();
    theCardShowsAPress();
    nobodyJumpsAside();
    keepsItsFaceAtOneSpeed();
    passwordsShutEveryEye();
    clickTapsOnce();
    neighboursFollowAFrameApart();
    onlyTheBodyMovesAndSoonStops();
    looksAtThePointer();
    excitedAfterFiveFastSeconds();
    fallsAsleepInOrderAndWakesFast();
    yawnsWhileResting();
    pettingMakesHeartsAndASound();
    choosesCats();
    newDayStartsFromZero();
    staysOnScreen();
    passwordsMoveNothing();
    lettersPopUpAndAreGone();
    everyKeyHasItsPlace();
    scriptsType();
    hasEveryWord();
    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
