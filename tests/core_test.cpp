// Plain checks of the rules the cats follow. Build and run: ./tests/run.sh
#include "../core/keys.h"
#include "../core/shapes.h"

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
    int step(double dt) { return nk_tick(core, t += dt); }
    int press(double dt, char key = 0) { // any key, a different one each time, unless one is asked for
        static const char any[] = "neko desk ";
        int spot = spotForCharacter(key ? key : any[typed++ % 10]);
        nk_key(core, spot, 1, nullptr);
        nk_key(core, spot, 0, nullptr);
        return step(dt);
    }
    size_t typed = 0;
    void rest(double seconds) { for (double e = t + seconds; t < e;) step(0.05); }
    int64_t count() { int64_t n; nk_today(core, &n); return n; }
    std::set<std::string> pictures() {
        const NkSprite *s;
        std::set<std::string> names;
        for (int i = 0, n = nk_sprites(core, &s); i < n; i++)
            if (s[i].image >= 0) names.insert(nk_image_path(s[i].image));
        return names;
    }
    float top(const char *path) { // where the picture's top edge is
        const NkSprite *s;
        for (int i = 0, n = nk_sprites(core, &s); i < n; i++)
            if (s[i].image >= 0 && !std::strcmp(nk_image_path(s[i].image), path)) return s[i].ty;
        return -1;
    }
    std::string letters() { // floating at the moment, oldest first
        const NkSprite *s;
        std::string all;
        for (int i = 0, n = nk_sprites(core, &s); i < n; i++)
            if (s[i].image == NK_TEXT) all += s[i].text;
        return all;
    }
    bool shows(const char *path) { return pictures().count(path) > 0; }
};

static void countsEveryPress() {
    Desk d;
    for (int i = 0; i < 100; i++) d.press(0.05);
    CHECK(d.count() == 100);
    nk_key(d.core, AT_Q, 1, nullptr); // two keys within one tick
    nk_key(d.core, AT_P, 1, nullptr);
    d.step(0.02);
    CHECK(d.count() == 102);
    nk_key(d.core, NK_SPOT_NONE, 1, nullptr); // a volume key
    d.step(0.02);
    CHECK(d.count() == 102);
}
static void someoneHoldingAKeyIsThere() {
    Desk d;
    nk_key(d.core, AT_W, 1, nullptr);
    d.rest(500);
    CHECK(d.count() == 1 && !d.shows("cats/ragdoll/sleep.png"));
    nk_release_keys(d.core);
    d.rest(130);
    CHECK(d.shows("cats/ragdoll/sleep.png"));
}
static void movesAtOnceAndStopsSoon() {
    const char *caps[] = {"keyboard/cap_cheese.png", "keyboard/cap_russian.png", "keyboard/cap_ragdoll.png"};
    Desk d;
    CHECK(d.step(0.02) != NK_LIVELY);
    float still[3], lowest = 0;
    for (int i = 0; i < 3; i++) still[i] = d.top(caps[i]);
    CHECK(d.press(0.02, 'a') == NK_LIVELY);
    for (int i = 0; i < 3; i++) lowest = std::max(lowest, d.top(caps[i]) - still[i]);
    CHECK(lowest > 10); // already well on its way in the frame that the press comes in with
    for (int i = 0; i < 900; i++) d.press(1 / 15.); // 15 a second for a minute
    d.rest(0.5);
    for (int i = 0; i < 3; i++) CHECK(d.top(caps[i]) == still[i]);
}
static void staysDownWhenOneCatIsPressedQuickly() {
    Desk d;
    nk_set_cats(d.core, 1);
    d.step(0.02);
    float still = d.top("keyboard/cap_cheese.png"), highest = 1e9f, lowest = 0;
    for (int i = 0; i < 120; i++) {
        if (i % 6 == 0) d.press(1 / 60.); // 10 a second
        else d.step(1 / 60.);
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
            if (press) d.press(1 / 60.);
            else d.step(1 / 60.);
            shut = d.shows("cats/russian/desk/eyes_closed.png") ? shut + 1 / 60. : 0;
            longest = std::max(longest, shut);
        }
        CHECK(longest > 0.05 && longest < 0.3);
    }
}
static void excitedAfterFiveFastSeconds() {
    Desk d;
    for (int i = 0; i < 40; i++) d.press(0.1);
    CHECK(!d.shows("fx/sparkle.png"));
    for (int i = 0; i < 15; i++) d.press(0.1);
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
    CHECK(d.press(0.02) == NK_LIVELY);
    CHECK(!d.shows("cats/cheese/sleep.png") || !d.shows("cats/russian/sleep.png") || !d.shows("cats/ragdoll/sleep.png"));
    std::set<std::string> startled;
    for (int i = 0; i < 29; i++) { // still typing while they wake
        if (i % 6 == 0) d.press(0.02);
        else d.step(0.02);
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
        d.press(0.02);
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
// Which cat went down on a press, by its keycap.
static int whoPresses(Desk &d, char key) {
    const char *caps[] = {"keyboard/cap_cheese.png", "keyboard/cap_russian.png", "keyboard/cap_ragdoll.png"};
    d.rest(1);
    float still[3];
    for (int i = 0; i < 3; i++) still[i] = d.top(caps[i]);
    d.press(1 / 60., key);
    d.step(1 / 30.);
    int who = -1;
    for (int i = 0; i < 3; i++)
        if (d.top(caps[i]) - still[i] > 10) who = who < 0 ? i : 9; // 9: more than one
    return who;
}
static void eachCatLooksAfterItsShare() {
    Desk d;
    for (char c : std::string("qwertyasdfgzxcvb16")) CHECK(whoPresses(d, c) == NK_RUSSIAN);
    for (char c : std::string("uiophjklnm,.\n\b7=")) CHECK(whoPresses(d, c) == NK_RAGDOLL);
    whoPresses(d, 'q');
    CHECK(whoPresses(d, ' ') == NK_RAGDOLL); // rested longer
    CHECK(whoPresses(d, ' ') == NK_RUSSIAN);
    for (int alone : {NK_CHEESE, NK_RUSSIAN, NK_RAGDOLL}) {
        nk_set_cats(d.core, 1 << alone);
        CHECK(whoPresses(d, 'q') == alone && whoPresses(d, 'p') == alone && whoPresses(d, ' ') == alone);
    }
    nk_set_cats(d.core, 1 << NK_CHEESE | 1 << NK_RAGDOLL); // the mouse stays with its cat
    CHECK(whoPresses(d, 'q') == NK_RAGDOLL && whoPresses(d, 'p') == NK_RAGDOLL);
    nk_set_cats(d.core, 1 << NK_RUSSIAN | 1 << NK_CHEESE);
    CHECK(whoPresses(d, 'q') == NK_RUSSIAN && whoPresses(d, 'p') == NK_RUSSIAN);
}
static void handsRestSeparately() {
    Desk d;
    auto rested = [&](int hand) { return nk_rested(d.core, hand); };
    d.rest(3);
    nk_mouse(d.core, 0.2, 0.7);
    d.press(0.02);
    CHECK(rested(NK_KEYS) < 0.1 && rested(NK_MOUSE) < 0.1);
    d.rest(2);
    nk_mouse(d.core, 0.2, 0.7); // told again, but still in the same place
    d.press(0.02);
    CHECK(rested(NK_KEYS) < 0.1 && rested(NK_MOUSE) > 1.9);
    nk_mouse_button(d.core, NK_LEFT, 1);
    d.rest(5);
    CHECK(rested(NK_KEYS) > 4.9 && rested(NK_MOUSE) < 0.1);
    nk_mouse_button(d.core, NK_LEFT, 0);
    d.rest(5);
    CHECK(rested(NK_MOUSE) > 4.9);
    nk_mouse_wheel(d.core, -1);
    CHECK(rested(NK_MOUSE) == 0 && rested(NK_KEYS) > 9.9);
    CHECK(d.count() == 2); // the mouse is never counted
}
static void passwordsMoveNothing() {
    Desk d;
    nk_key(d.core, AT_A, 1, nullptr);
    nk_set_private(d.core, 1);
    float still = d.top("keyboard/cap_russian.png");
    for (int i = 0; i < 60; i++) {
        d.press(1 / 60., 'a');
        CHECK(d.top("keyboard/cap_russian.png") == still && d.shows("cats/cheese/desk/eyes_closed.png") && !d.shows("cats/cheese/desk/eyes_open.png"));
    }
    CHECK(d.count() == 0);
    d.rest(60);
    CHECK(d.shows("cats/russian/desk/eyes_closed.png")); // no small habits meanwhile
    nk_set_private(d.core, 0);
    d.press(0.02, 'a');
    CHECK(d.count() == 1);
}
static void lettersFloatUpAndAreGone() {
    Desk d;
    auto type = [&](int spot, const char *shows) { nk_key(d.core, spot, 1, shows), nk_key(d.core, spot, 0, nullptr), d.step(1 / 60.); };
    type(AT_G, "ㅎ");
    type(AT_K, "ㅏ");
    type(AT_SHIFT, nullptr); // nothing to show
    CHECK(d.letters() == "ㅎㅏ");
    float from = 0, to = 0;
    const NkSprite *s;
    auto height = [&] { int n = nk_sprites(d.core, &s); return s[n - 1].ty; };
    from = height();
    for (int i = 0; i < 18; i++) CHECK(d.step(1 / 60.) == NK_LIVELY);
    to = height();
    CHECK(to < from - 10);
    for (int i = 0; i < 80; i++) d.step(1 / 60.);
    CHECK(d.letters().empty());
    for (int i = 0; i < 40; i++) type(AT_A, "A");
    CHECK(d.letters().size() == 16); // never more than that at a time
    nk_set_private(d.core, 1);       // gone at once, and nothing new
    type(AT_A, "A");
    CHECK(d.letters().empty());
    nk_set_private(d.core, 0);
    nk_set_letters(d.core, 0);
    type(AT_A, "A");
    CHECK(d.letters().empty() && d.count() == 44);
    nk_set_letters(d.core, 1);
    type(AT_A, "a name far too long for a keycap");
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
        CHECK(spot != NO_SPOT && nk_spot_for_mac(k.mac, NK_ANSI) == spot && nk_spot_for_windows(k.windows, 0) == spot);
    }
    for (int c = 'a'; c <= 'z'; c++) // every letter has a key of its own
        for (int other = 'a'; other < c; other++) CHECK(spotForCharacter(char(c)) != spotForCharacter(char(other)));
    CHECK(nk_spot_for_mac(0x32, NK_ISO) == AT_Z && nk_spot_for_mac(0x0A, NK_ISO) == AT_Q);  // the key by the left shift, the key by 1
    CHECK(nk_spot_for_mac(0x32, NK_JIS) == AT_Q && nk_spot_for_mac(0x2A, NK_JIS) == AT_L && nk_spot_for_mac(0x2A, NK_ISO) == AT_L);
    CHECK(nk_spot_for_mac(0x66, NK_JIS) == AT_PAW && nk_spot_for_mac(0x68, NK_JIS) == AT_PAW_R); // eisu, kana
    CHECK(nk_spot_for_mac(0x5D, NK_JIS) == AT_P && nk_spot_for_mac(0x5E, NK_JIS) == AT_DOT);     // yen, underscore
    CHECK(nk_spot_for_windows(0x56, 0) == AT_Z && nk_spot_for_windows(0x7D, 0) == AT_P && nk_spot_for_windows(0x73, 0) == AT_DOT);
    CHECK(nk_spot_for_windows(0x72, 0) == AT_PAW_R && nk_spot_for_windows(0x38, 1) == AT_PAW_R); // hangul, on its own or as right alt
    CHECK(nk_spot_for_windows(0x1C, 1) == AT_ENTER && nk_spot_for_windows(0x53, 1) == AT_BACK);
    // Keys that type nothing have a name to show, all others leave it to the layout.
    for (auto &k : keys) {
        bool letter = k.key > ' ';
        CHECK((nk_key_name_for_mac(k.mac, NK_ANSI) == nullptr) == letter && (nk_key_name_for_windows(k.windows, 0) == nullptr) == letter);
    }
    CHECK(!std::strcmp(nk_key_name_for_mac(0x66, NK_JIS), "英数") && !std::strcmp(nk_key_name_for_mac(0x66, NK_ANSI), "한자"));
    CHECK(!std::strcmp(nk_key_name_for_windows(0x4B, 0), "4") && !std::strcmp(nk_key_name_for_windows(0x4B, 1), "←"));
    CHECK(nk_spot_for_mac(0x48, NK_ANSI) == NO_SPOT && nk_spot_for_windows(0x30, 1) == NO_SPOT); // volume up
    for (int keypad : {0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5B, 0x5C}) CHECK(nk_spot_for_mac(keypad, NK_ANSI) != NO_SPOT);
    CHECK(kPlaces[AT_BACK].column + kPlaces[AT_BACK].width == kColumns && kPlaces[AT_ENTER].column + kPlaces[AT_ENTER].width == kColumns);
    CHECK(kPlaces[AT_SHIFT_R].column + kPlaces[AT_SHIFT_R].width == kColumns && kPlaces[AT_PAW_R].column + kPlaces[AT_PAW_R].width == kColumns);
}
static float areaOf(const std::vector<Pt> &loop) {
    float twice = 0;
    for (size_t i = 0; i < loop.size(); i++) {
        Pt a = loop[i], b = loop[(i + 1) % loop.size()];
        twice += a.x * b.y - b.x * a.y;
    }
    return std::fabs(twice) / 2;
}
static void outlinesFollowTheShapes() {
    Field ball({{{101, 57}, 40}, {{101, 57}, 40}});
    auto loops = ball.outline(0);
    CHECK(loops.size() == 1 && std::fabs(areaOf(loops[0]) - 5026) < 30);
    for (Pt p : loops[0]) CHECK(std::fabs(std::hypot(p.x - 101, p.y - 57) - 40) < 0.4f);
    auto around = ball.outline(3.8f)[0];
    for (Pt p : around) CHECK(std::fabs(std::hypot(p.x - 101, p.y - 57) - 43.8f) < 0.4f); // evenly thick all round

    Field ring({{{0, 0}, 20}, {{120, 0}, 20}}); // four tubes around a gap
    ring.blend(Field({{{120, 0}, 20}, {{120, 120}, 20}}), 6);
    ring.blend(Field({{{120, 120}, 20}, {{0, 120}, 20}}), 6);
    ring.blend(Field({{{0, 120}, 20}, {{0, 0}, 20}}), 6);
    CHECK(ring.outline(0).size() == 2 && ring.at({0, 60}) < -19 && ring.at({60, 60}) > 10 && ring.at({500, 60}) == Field::kFar);
    for (auto &loop : ring.outline(0))
        for (size_t i = 0; i < loop.size(); i++) { // no gaps, no jumps
            Pt a = loop[i], b = loop[(i + 1) % loop.size()];
            CHECK(std::hypot(a.x - b.x, a.y - b.y) < Field::kStep * 1.5f);
        }

    Field stripe({{{101, 0}, 8}, {{101, 100}, 8}});
    stripe.within(ball, 5);
    auto cut = stripe.outline(0)[0];
    for (Pt p : cut) CHECK(ball.at(p) < -4);

    auto line = spline({{0, 0}, {50, 80}, {100, 0}}, 8);
    CHECK(line.size() == 17 && line[8].x == 50 && line[8].y == 80 && line[16].x == 100);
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
    eachCatLooksAfterItsShare();
    handsRestSeparately();
    passwordsMoveNothing();
    lettersFloatUpAndAreGone();
    everyKeyHasItsPlace();
    movesAtOnceAndStopsSoon();
    staysDownWhenOneCatIsPressedQuickly();
    eyesNeverStayShutWhileTyping();
    excitedAfterFiveFastSeconds();
    fallsAsleepInOrderAndWakesFast();
    pettingMakesHeartsAndASound();
    choosesCats();
    newDayStartsFromZero();
    staysOnScreen();
    outlinesFollowTheShapes();
    scriptsType();
    hasEveryWord();
    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
