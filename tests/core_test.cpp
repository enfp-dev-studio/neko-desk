// Plain checks of the rules the cats follow. Build and run: ./tests/run.sh
#include "../core/keys.h"

struct Vec { float x, y; };
struct Placed { const char *picture; Vec at; };
struct CatsKey { float upTo; Vec letter; };
struct Eyes { float x, y, apart; };
enum { LEFT, RIGHT };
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
    std::string paws(const char *cat = "cheese") { // "sit left_rest right_down3", or nothing while it sits up, lies down or sleeps
        std::string all_, last, dir = std::string("scene/") + cat + "/";
        for (auto &s : all()) {
            std::string path = s.image >= 0 ? nk_image_path(s.image) : "";
            if (path == last || path.rfind(dir, 0)) continue;
            last = path;
            std::string name = path.substr(dir.size(), path.size() - dir.size() - 4), piece = name.substr(name.find('/') + 1);
            if (piece == "body") all_ = name.substr(0, 3);
            if (!piece.rfind("left_", 0) || !piece.rfind("right_", 0)) all_ += " " + piece;
        }
        return all_;
    }
    std::string look(const char *cat = "cheese") { // which picture of the whole cat it is
        for (const char *name : {"sit/body", "down1", "down2", "lie/body", "asleep"})
            if (shows(std::string("scene/") + cat + "/" + name + ".png")) return name;
        return "";
    }
    std::string keys() { // of the cat on the left: v is down
        std::string all_;
        for (int k = 1; k <= 3; k++) all_ += find("scene/keyboard/key" + std::to_string(k) + "_down.png").to > 0 ? 'v' : '.';
        return all_;
    }
    void type(double perSecond, double seconds) {
        for (double e = t + seconds; t < e - 1e-6; step())
            if (t >= next - 1e-6) tap(int(typed++ * 2 % 3)), next = std::max(t, next) + 1 / perSecond;
    }
    double next = 0; // press
    Vec eyes(int b = NK_CHEESE) { // wherever the picture of the moment has them
        static const char *cats[] = {"cheese", "russian", "ragdoll"}, *looks[] = {"sit/body", "down1", "down2", "lie/body", "asleep"};
        for (int i = 0; i < 5; i++) {
            const Eyes e = motion::eyes[b][i];
            std::string path = std::string("scene/") + cats[b] + "/" + looks[i] + ".png";
            for (auto &s : all()) {
                if (s.image < 0 || path != nk_image_path(s.image)) continue;
                float u = e.x - placed(path).x, v = e.y - placed(path).y;
                if (v >= s.from && v < s.to) return {s.a * u + s.c * v + s.tx, s.b * u + s.d * v + s.ty};
            }
        }
        return {-1, -1};
    }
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
    CHECK(d.count() == 1 && !d.shows("scene/ragdoll/asleep.png") && d.paws() == "sit left_down1 right_rest");
    nk_release_keys(d.core);
    d.rest(130);
    CHECK(d.shows("scene/ragdoll/asleep.png") && d.paws() == "sit left_rest right_rest");
}
static void pressesInTheSameFrame() {
    Desk d;
    nk_set_cats(d.core, 1);
    d.step();
    CHECK(d.paws() == "sit left_rest right_rest" && d.keys() == "...");
    d.tap(0);
    CHECK(d.step() == NK_LIVELY);
    CHECK(d.paws() == "sit left_up1 right_rest" && d.keys() == "v..");
    for (int i = 0; i < 9; i++) { d.step(); CHECK(d.paws() == "sit left_down1 right_rest" && d.keys() == "v.."); }
    for (int i = 0; i < 4; i++) { d.step(); CHECK(d.paws() == "sit left_up1 right_rest" && d.keys() == "..."); }
    d.step();
    CHECK(d.paws() == "sit left_rest right_rest" && d.keys() == "...");
    d.type(8, 2);
    d.rest(0.5);
    d.tap(0);
    d.step();
    CHECK(d.paws() == "lie left_up1 right_rest" && d.keys() == "v..");
    for (int i = 0; i < 7; i++) { d.step(); CHECK(d.paws() == "lie left_down1 right_rest" && d.keys() == "v.."); }
    for (int i = 0; i < 3; i++) { d.step(); CHECK(d.paws() == "lie left_up1 right_rest" && d.keys() == "..."); }
    d.step();
    CHECK(d.paws() == "lie left_rest right_rest");
}
static void comesUpBetweenPressesOfOneKey() {
    Desk d;
    nk_set_cats(d.core, 1);
    d.tap(2);
    for (int i = 0; i < 4; i++) d.step();
    d.tap(2);
    d.step();
    CHECK(d.paws() == "sit left_rest right_up3" && d.keys() == "...");
    d.step();
    CHECK(d.paws() == "sit left_rest right_down3" && d.keys() == "..v");
}
static void pawsShareTheKeys() {
    Desk d;
    nk_set_cats(d.core, 1);
    auto after = [&](int key, int frames) { d.tap(key); for (int i = 0; i < frames; i++) d.step(); return d.paws(); };
    CHECK(after(0, 3) == "sit left_down1 right_rest");
    CHECK(after(1, 3) == "sit left_down1 right_down2" && d.keys() == "vv.");
    CHECK(after(2, 1) == "sit left_down1 right_up3" && d.keys() == "v.v"); // the right paw has both of the others
    d.rest(2);
    d.tap(1), d.tap(2);
    d.step(), d.step();
    CHECK(d.paws() == "sit left_rest right_down3" && d.keys() == ".vv"); // too quick for one paw, but every press is seen
    d.step(), d.step();
    CHECK(d.keys() == "..v");
    d.rest(3);
    d.down(0); // held, as shift is
    d.rest(2);
    CHECK(d.paws() == "sit left_down1 right_rest");
    d.type(8, 1.5);
    d.up(0);
    d.rest(0.5);
    CHECK(d.paws() == "lie left_rest right_rest" && d.keys() == "...");
    CHECK(after(1, 1) == "lie left_rest right_up2");
    CHECK(after(1, 3) == "lie left_rest right_down2" && d.keys() == ".v.");
    CHECK(after(2, 3) == "lie left_rest right_down3" && d.keys() == "..v");
    CHECK(after(0, 3) == "lie left_down1 right_down3" && d.keys() == "v.v");
    CHECK(after(1, 3) == "lie left_down1 right_down2" && d.keys() == "vv.");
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
            std::string now = d.paws().substr(0, 3);
            if (!now.empty() && now != last) seen++, last = now;
        }
        CHECK(seen == changes);
        d.rest(3);
        CHECK(d.paws() == "sit left_rest right_rest"); // and up again when it is over
    }
    Desk d;
    nk_set_cats(d.core, 1);
    int seen = 0;
    std::string last = "sit";
    for (int i = 0; i < 440; i++) { // faster and faster, then slower and slower
        d.type(1 + 9 * std::max(0., std::sin(3.14159 * i / 400)), 0.1);
        std::string now = d.paws().substr(0, 3);
        if (!now.empty() && now != last) seen++, last = now;
    }
    CHECK(seen == 2);
}
static void changesWithoutAJump() {
    Desk d;
    nk_set_cats(d.core, 1);
    d.step();
    auto head = [&] { return d.eyes().y; };
    float last = head(), first = last, before = 0;
    std::string looks = d.look();
    bool pressed = false;
    for (int i = 0; i < 60; i++) {
        if (i % 7 == 0) d.tap(i / 7 % 3, "A");
        d.step();
        if (looks.substr(looks.rfind(' ') + 1) != d.look()) looks += " " + d.look();
        float now = head(), step = now - last;
        CHECK(std::fabs(step) < 13 && std::fabs(step - before) < 6); // it never jumps, not even to another picture
        if (i % 7 == 0 && d.paws().empty()) {
            pressed = true;
            CHECK(d.keys()[size_t(i / 7 % 3)] == 'v' && !d.letters().empty());
        }
        last = now, before = step;
    }
    CHECK(looks == "sit/body down1 down2 lie/body" && pressed && last > first + 80);
    d.rest(1.9);
    last = head();
    for (int i = 0; i < 90; i++) {
        d.step();
        if (looks.substr(looks.rfind(' ') + 1) != d.look()) looks += " " + d.look();
        CHECK(std::fabs(head() - last) < 13);
        last = head();
    }
    CHECK(looks == "sit/body down1 down2 lie/body down2 down1 sit/body");
    // Typing sets in again half way up.
    d.type(8, 1), d.rest(1.9);
    while (d.look() != "down1") d.step();
    last = head();
    for (int i = 0; i < 90; i++) {
        if (i % 12 == 0) d.tap(0);
        d.step();
        if (i % 12 == 0) CHECK(d.keys()[0] == 'v'); // the key answers at once, whatever the cat is doing
        CHECK(std::fabs(head() - last) < 13);
        last = head();
    }
    CHECK(d.look() == "lie/body");
    // The head stays in one piece on its way to sleep as well, and up again.
    d.rest(237);
    last = head(), before = 0;
    std::set<std::string> seen;
    for (int i = 0; i < 600; i++) {
        if (i == 540) d.tap(0);
        d.step();
        seen.insert(d.look());
        float now = head(), step = now - last;
        CHECK(std::fabs(step) < 16 && std::fabs(step - before) < 7);
        last = now, before = step;
    }
    CHECK(seen.size() == 5);
    // Nor does it when typing cuts a yawn short.
    d.rest(19);
    while (!d.shows("scene/cheese/sit/mouth_joy.png")) d.step();
    for (int i = 0; i < 25; i++) d.step();
    last = head();
    d.tap(0);
    for (int i = 0; i < 30; i++) {
        d.step();
        CHECK(std::fabs(head() - last) < 5);
        last = head();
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
            CHECK(std::fabs(now.x - last[b].x) < 9 && std::fabs(now.y - last[b].y) < 15);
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
            if (d.look() != "lie/body") break;
            bool smiles = d.shows("scene/cheese/lie/mouth_joy.png");
            changes += smiles != smiled;
            smiled = smiles;
        }
        CHECK(changes <= 1);
    }
}
static void rowsMeet() {
    Desk d;
    for (int i = 0; i < 250; i++) { // lying down, and sitting up again
        if (i < 40) d.press(0.03);
        else d.step();
        auto all = d.all();
        for (size_t n = 1; n < all.size(); n++) {
            const NkSprite &a = all[n - 1], &b = all[n];
            CHECK(b.image < 0 || b.from < b.to);
            if (a.image != b.image || a.image < 0 || !b.from) continue;
            CHECK(std::fabs(a.to - b.from) < 1e-3f && std::fabs(a.d * a.to + a.ty - b.d * b.from - b.ty) < 1e-3f);
            const float left = d.placed(nk_image_path(a.image)).x;
            for (float x : {110 - left, 550 - left}) CHECK(std::fabs(a.a * x + a.c * a.to + a.tx - b.a * x - b.c * b.from - b.tx) < 0.8f); // as far out as a cat reaches
        }
    }
}
static void clickTapsOnce() {
    Desk d;
    nk_set_cats(d.core, 1);
    nk_click(d.core);
    for (int i = 0; i < 3; i++) d.step();
    CHECK(d.paws() == "sit left_rest right_down2" && d.keys() == ".v." && d.letters().empty());
    for (int i = 0; i < 12; i++) d.step();
    CHECK(d.paws() == "sit left_rest right_rest");
    for (int i = 0; i < 20; i++) nk_click(d.core), d.rest(0.1);
    CHECK(!d.paws().rfind("sit", 0)); // however many: it is not typing
    d.type(8, 1.5);
    d.rest(0.4);
    nk_click(d.core);
    for (int i = 0; i < 3; i++) d.step();
    CHECK(d.paws() == "lie left_rest right_down3" && d.keys() == "..v");
    nk_set_cats(d.core, 1 << NK_RAGDOLL | 1);
    d.rest(130);
    CHECK(d.shows("scene/ragdoll/asleep.png"));
    nk_click(d.core);
    d.rest(1);
    CHECK(d.shows("scene/ragdoll/asleep.png")); // only typing wakes them
}
static void neighboursFollowAFrameApart() {
    Desk d;
    d.tap(0);
    d.step();
    CHECK(d.paws("cheese") == "sit left_up1 right_rest" && d.paws("russian") == "sit left_rest right_rest");
    d.step();
    CHECK(d.paws("cheese") == "sit left_down1 right_rest" && d.paws("russian") == "sit left_up1 right_rest" && d.paws("ragdoll") == "sit left_rest right_rest");
    d.step();
    CHECK(d.paws("russian") == "sit left_down1 right_rest" && d.paws("ragdoll") == "sit left_up1 right_rest");
    d.rest(2);
    int lay[3] = {};
    for (int i = 0; i < 120; i++) { // they lie down three frames apart
        if (i % 8 == 0) d.down(0);
        d.step();
        const char *names[] = {"cheese", "russian", "ragdoll"};
        for (int b = 0; b < 3; b++)
            if (!lay[b] && !d.paws(names[b]).rfind("lie left_down1", 0)) lay[b] = i;
    }
    CHECK(lay[0] > 0 && lay[1] == lay[0] + 3 && lay[2] == lay[0] + 6);
    for (int i = 0; i < 15; i++) d.up(0);
    nk_set_cats(d.core, 1 << NK_RAGDOLL); // alone there is nobody to wait for
    d.rest(3);
    d.tap(2);
    d.step();
    CHECK(d.paws("ragdoll") == "sit left_rest right_up3");
}
static void onlyTheBodyMovesAndSoonStops() {
    Desk d;
    nk_set_cats(d.core, 1);
    d.type(10, 2);
    NkSprite base = d.find("scene/keyboard/base.png");
    float highest = 1e9f, lowest = -1e9f, jump = 0, last = d.find("scene/cheese/lie/body.png").ty;
    for (int i = 0; i < 600; i++) { // ten a second
        if (i % 6 == 0) d.press();
        else d.step();
        NkSprite now = d.find("scene/keyboard/base.png");
        CHECK(now.tx == base.tx && now.ty == base.ty && now.a == 1 && now.d == 1);
        for (auto &s : d.all()) // paws on a key stand still
            if (s.image >= 0 && std::strstr(nk_image_path(s.image), "_down") && s.to == 400 && s.from > 0) CHECK(s.a == 1 && s.c == 0 && s.d == 1);
        float y = d.find("scene/cheese/lie/body.png").ty;
        highest = std::min(highest, y);
        lowest = std::max(lowest, y);
        jump = std::max(jump, std::fabs(y - last));
        last = y;
    }
    CHECK(lowest - highest > 2 && lowest - highest < 16 && jump < 5);
    for (int i = 0; i < 900; i++) d.press(1 / 15.); // 15 a second for a minute
    for (int i = 0; i < 30; i++) d.step();
    CHECK(d.paws() == "lie left_rest right_rest" && d.keys() == "...");
    int state = NK_LIVELY;
    for (int i = 0; i < 240; i++) state = d.step(); // it sits up after two seconds
    CHECK(state == NK_SLOW && d.paws() == "sit left_rest right_rest");
}
static void looksAtThePointer() {
    Desk d;
    nk_set_cats(d.core, 1);
    auto eyes = [&] { // on the face, whatever the body does
        NkSprite e = d.find("scene/cheese/sit/eyes_open.png"), b = d.find("scene/cheese/sit/body.png");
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
            float x = s.tx + 200 * s.a - (motion::sceneW - motion::side) / 2 - float(b - 1) * motion::gap - motion::eyes[b][3].x;
            if (s.image >= 0 && !std::strcmp(nk_image_path(s.image), "fx/sparkle.png")) CHECK(std::fabs(x) > 100);
        }
    d.rest(1.1);
    CHECK(d.shows("scene/russian/lie/eyes_open.png") || d.shows("scene/russian/lie/eyes_blink.png"));
}
static void fallsAsleepInOrderAndWakesFast() {
    Desk d;
    d.rest(119);
    CHECK(d.look("ragdoll") == "sit/body");
    d.rest(2);
    CHECK(d.look("ragdoll") == "lie/body" && d.shows("scene/ragdoll/lie/eyes_blink.png")); // first it lies down, then the chin goes down
    d.rest(10);
    CHECK(d.look("ragdoll") == "asleep" && d.paws("ragdoll").empty());
    CHECK(d.look("cheese") != "asleep" && nk_purring(d.core));
    d.rest(120);
    CHECK(d.look("cheese") == "asleep" && d.look("russian") != "asleep");
    d.rest(120);
    CHECK(d.look("russian") == "asleep");
    d.tap(0);
    CHECK(d.step() == NK_LIVELY);
    CHECK(d.keys() == "v.."); // the press is seen at once, even now
    for (int i = 0; i < 35; i++) d.step();
    for (const char *b : {"cheese", "russian", "ragdoll"}) CHECK(d.paws(b) == "sit left_rest right_rest");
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
        CHECK(c.x >= 0 && c.y >= 0 && c.x + c.w <= nk_scene_width() && c.w >= 400 + (here - 1) * 500);
    }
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
        CHECK(d.paws() == "sit left_rest right_rest" && d.keys() == "..." && d.shows("scene/cheese/sit/eyes_blink.png") && !d.shows("scene/cheese/sit/eyes_open.png"));
    }
    CHECK(d.count() == 0);
    d.rest(60);
    CHECK(d.shows("scene/russian/sit/eyes_blink.png") && !d.shows("scene/russian/sit/mouth_joy.png")); // no yawns meanwhile
    nk_set_private(d.core, 0);
    d.press();
    CHECK(d.count() == 1);
    d.type(8, 2);
    CHECK(d.look() == "lie/body");
    nk_set_private(d.core, 1);
    d.rest(500);
    CHECK(d.look() == "lie/body" && d.shows("scene/cheese/lie/eyes_blink.png")); // it stays as it is: on the way up its eyes would be open
    nk_set_private(d.core, 0);
    d.rest(3);
    CHECK(d.look() == "lie/body" || d.look() == "asleep" || d.look() == "sit/body");
}
static void passwordsShutEveryEye() {
    auto open = [](Desk &d) {
        for (auto &s : d.all())
            for (const char *name : {"/eyes_open", "/eyes_joy", "/down1", "/down2"})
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
                CHECK(std::fabs(d.eyes(b).y - last[b].y) < 15);
                last[b] = d.eyes(b);
            }
        }
        d.rest(5);
        nk_set_private(d.core, 0);
        std::string looks;
        for (int i = 0; i < 90; i++) {
            d.step();
            if (looks.substr(looks.rfind(' ') + 1) != d.look()) looks += " " + d.look();
        }
        CHECK(looks == " sit/body" || looks == " lie/body down2 down1 sit/body"); // nobody lies down for what was typed before
    }
    // Presses on their way to the neighbours, and keys that are let go meanwhile.
    Desk d;
    auto down = [&] {
        int n = 0;
        for (int k = 1; k <= 3; k++) n += d.times("scene/keyboard/key" + std::to_string(k) + "_down.png");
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
    rowsMeet();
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
