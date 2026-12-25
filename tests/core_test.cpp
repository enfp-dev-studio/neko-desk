// Plain checks of the rules the cats follow. Build and run: ./tests/run.sh
#include "../core/neko.h"

#include <algorithm>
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
        nk_tick(core, t, 0, 0);
    }
    ~Desk() { nk_destroy(core); }
    int step(double dt, int downs = 0, int ups = 0) { return nk_tick(core, t += dt, downs, ups); }
    void rest(double seconds) { for (double e = t + seconds; t < e;) step(0.05); }
    int64_t count() { int64_t n; nk_today(core, &n); return n; }
    std::set<std::string> pictures() {
        const NkSprite *s;
        std::set<std::string> names;
        for (int i = 0, n = nk_sprites(core, &s); i < n; i++) names.insert(nk_image_path(s[i].image));
        return names;
    }
    float top(const char *path) { // where the picture's top edge is
        const NkSprite *s;
        for (int i = 0, n = nk_sprites(core, &s); i < n; i++)
            if (!std::strcmp(nk_image_path(s[i].image), path)) return s[i].ty;
        return -1;
    }
    bool shows(const char *path) { return pictures().count(path) > 0; }
};

static void countsEveryPress() {
    Desk d;
    for (int i = 0; i < 100; i++) d.step(0.05, 1, 1);
    CHECK(d.count() == 100);
}
static void heldKeyKneadsOnlyAFewTimes() {
    Desk d;
    for (int i = 0; i < 60; i++) d.step(0.05, 1, 0);
    CHECK(d.count() == 3);
    d.step(0.05, 0, 1);
    d.step(0.05, 1, 1);
    CHECK(d.count() == 4);
}
static void movesAtOnceAndStopsSoon() {
    const char *caps[] = {"keyboard/cap_cheese.png", "keyboard/cap_russian.png", "keyboard/cap_ragdoll.png"};
    Desk d;
    CHECK(d.step(0.02) != NK_LIVELY);
    float still[3], lowest = 0;
    for (int i = 0; i < 3; i++) still[i] = d.top(caps[i]);
    CHECK(d.step(0.02, 1, 0) == NK_LIVELY);
    d.step(1 / 60.);
    for (int i = 0; i < 3; i++) lowest = std::max(lowest, d.top(caps[i]) - still[i]);
    CHECK(lowest > 10); // already well on its way one frame later
    for (int i = 0; i < 900; i++) d.step(1 / 15., 1, 1); // 15 a second for a minute
    d.rest(0.5);
    for (int i = 0; i < 3; i++) CHECK(d.top(caps[i]) == still[i]);
}
static void staysDownWhenOneCatIsPressedQuickly() {
    Desk d;
    nk_set_cats(d.core, 1);
    d.step(0.02);
    float still = d.top("keyboard/cap_cheese.png"), highest = 1e9f, lowest = 0;
    for (int i = 0; i < 120; i++) {
        d.step(1 / 60., i % 6 == 0, i % 6 == 0); // 10 a second
        if (i < 30) continue;
        highest = std::min(highest, d.top("keyboard/cap_cheese.png") - still);
        lowest = std::max(lowest, d.top("keyboard/cap_cheese.png") - still);
    }
    CHECK(lowest > 50 && highest > lowest * 0.6f);
}
static void eyesNeverStayShutWhileTyping() {
    for (double rate : {1., 2., 5., 10., 15.}) {
        Desk d;
        nk_set_cats(d.core, 2);
        double shut = 0, longest = 0, next = 0;
        for (double t = 0; t < 4.5; t += 1 / 60.) { // before they get excited
            bool press = t >= next;
            if (press) next += 1 / rate;
            d.step(1 / 60., press, press);
            shut = d.shows("cats/russian/desk/eyes_closed.png") ? shut + 1 / 60. : 0;
            longest = std::max(longest, shut);
        }
        CHECK(longest > 0.05 && longest < 0.3);
    }
}
static void excitedAfterFiveFastSeconds() {
    Desk d;
    for (int i = 0; i < 40; i++) d.step(0.1, 1, 1);
    CHECK(!d.shows("fx/sparkle.png"));
    for (int i = 0; i < 15; i++) d.step(0.1, 1, 1);
    CHECK(d.shows("fx/sparkle.png") && d.shows("cats/russian/desk/eyes_happy.png"));
}
static void fallsAsleepInOrderAndWakesFast() {
    Desk d;
    d.rest(115);
    CHECK(!d.shows("cats/ragdoll/sleep.png"));
    d.rest(20);
    CHECK(d.shows("cats/ragdoll/sleep.png") && !d.shows("cats/cheese/sleep.png"));
    CHECK(nk_purring(d.core));
    d.rest(120);
    CHECK(d.shows("cats/cheese/sleep.png") && !d.shows("cats/russian/sleep.png"));
    d.rest(120);
    CHECK(d.shows("cats/russian/sleep.png"));
    CHECK(d.step(0.02, 1, 1) == NK_LIVELY);
    CHECK(!d.shows("cats/cheese/sleep.png") || !d.shows("cats/russian/sleep.png") || !d.shows("cats/ragdoll/sleep.png"));
    std::set<std::string> startled;
    for (int i = 0; i < 29; i++) { // still typing while they wake
        d.step(0.02, i % 6 == 0, i % 6 == 0);
        for (auto &p : d.pictures())
            if (p.find("startle_air") != std::string::npos) startled.insert(p);
    }
    CHECK(startled.size() == 1);
    for (const char *b : {"cheese", "russian", "ragdoll"}) CHECK(d.shows((std::string("cats/") + b + "/desk/body.png").c_str()));
}
static void pettingMakesHeartsAndASound() {
    Desk d;
    CHECK(nk_next_sound(d.core) == nullptr);
    nk_pet(d.core, NK_RUSSIAN);
    d.step(0.02);
    CHECK(d.shows("fx/heart.png") && d.shows("cats/russian/desk/eyes_happy.png"));
    const char *s = nk_next_sound(d.core);
    CHECK(s && std::strstr(s, "russian"));
}
static void choosesCats() {
    for (int mask = 1; mask < 8; mask++) {
        Desk d;
        nk_set_cats(d.core, mask);
        d.step(0.02, 1, 1);
        const char *names[] = {"cheese", "russian", "ragdoll"};
        for (int b = 0; b < 3; b++)
            CHECK(d.shows((std::string("cats/") + names[b] + "/desk/body.png").c_str()) == bool(mask >> b & 1));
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
static void scriptsAddUp() {
    NkScript *s = nk_script("keys 1 3 5\npet 2 ragdoll\n");
    CHECK(nk_script_keys(s, 0.5) == 0 && nk_script_keys(s, 10) >= 9);
    CHECK(nk_script_pet(s, 1) == -1 && nk_script_pet(s, 2) == NK_RAGDOLL && nk_script_pet(s, 3) == -1);
}
static void hasEveryWord() {
    for (int l = 0; l < NK_LANGUAGES; l++)
        for (int i = 0; i < NK_TEXTS; i++) CHECK(nk_text(l, i) != nullptr);
    CHECK(nk_language("ko-KR") == NK_KO && nk_language("ja") == NK_JA && nk_language("fr") == NK_EN);
}

int main() {
    countsEveryPress();
    heldKeyKneadsOnlyAFewTimes();
    movesAtOnceAndStopsSoon();
    staysDownWhenOneCatIsPressedQuickly();
    eyesNeverStayShutWhileTyping();
    excitedAfterFiveFastSeconds();
    fallsAsleepInOrderAndWakesFast();
    pettingMakesHeartsAndASound();
    choosesCats();
    newDayStartsFromZero();
    staysOnScreen();
    scriptsAddUp();
    hasEveryWord();
    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
