// Plain checks of the rules the cats follow. Build and run: ./tests/run.sh
#include "../core/keys.h"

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
    std::string paws(const char *cat = "cheese") { // "left_up right_down3"
        std::string both, dir = std::string("scene/") + cat + "/";
        for (auto &s : all()) {
            std::string path = s.image >= 0 ? nk_image_path(s.image) : "";
            if (path.rfind(dir + "left_", 0) && path.rfind(dir + "right_", 0)) continue;
            both += (both.empty() ? "" : " ") + path.substr(dir.size(), path.size() - dir.size() - 4);
        }
        return both;
    }
    std::string letters() { // up at the moment, oldest first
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
    CHECK(d.count() == 1 && !d.shows("scene/ragdoll/asleep.png") && d.paws() == "left_down1 right_up");
    nk_release_keys(d.core);
    d.rest(130);
    CHECK(d.shows("scene/ragdoll/asleep.png") && d.paws() == "left_up right_up");
}
static void pressesInTheSameFrame() {
    Desk d;
    nk_set_cats(d.core, 1);
    d.step();
    CHECK(d.paws() == "left_up right_up" && d.shows("scene/keyboard/key1_up.png"));
    d.tap(0);
    CHECK(d.step() == NK_LIVELY);
    CHECK(d.paws() == "left_mid1 right_up" && d.shows("scene/keyboard/key1_down.png") && !d.shows("scene/keyboard/key1_up.png"));
    for (int i = 0; i < 5; i++) { d.step(); CHECK(d.paws() == "left_down1 right_up" && d.shows("scene/keyboard/key1_down.png")); }
    for (int i = 0; i < 2; i++) { d.step(); CHECK(d.paws() == "left_mid1 right_up"); }
    d.step();
    CHECK(d.paws() == "left_up right_up" && d.shows("scene/keyboard/key1_up.png"));
}
static void comesUpBetweenPressesOfOneKey() {
    Desk d;
    nk_set_cats(d.core, 1);
    d.tap(2);
    for (int i = 0; i < 4; i++) d.step();
    d.tap(2);
    d.step();
    CHECK(d.paws() == "left_up right_mid3" && d.shows("scene/keyboard/key3_up.png"));
    d.step();
    CHECK(d.paws() == "left_up right_down3" && d.shows("scene/keyboard/key3_down.png"));
}
static void pawsShareTheKeys() {
    Desk d;
    nk_set_cats(d.core, 1);
    auto after = [&](int key, int frames) { d.tap(key); for (int i = 0; i < frames; i++) d.step(); return d.paws(); };
    CHECK(after(1, 20) == "left_up right_up");
    CHECK(after(1, 3) == "left_down2 right_up");  // the middle one is for the left paw
    CHECK(after(0, 3) == "left_down1 right_up");
    CHECK(after(1, 3) == "left_down1 right_down2"); // which was busy at the left one just now
    CHECK(after(1, 3) == "left_up right_down2");  // never two paws on one key
    CHECK(after(2, 2) == "left_up right_down3");
    d.rest(1);
    d.down(0); // held, as shift is
    d.rest(1);
    CHECK(after(1, 3) == "left_down1 right_down2" && after(2, 3) == "left_down1 right_down3");
    d.up(0);
    d.rest(1);
    CHECK(d.paws() == "left_up right_up");
}
static void clickTapsWithBothPaws() {
    Desk d;
    nk_set_cats(d.core, 1);
    nk_click(d.core);
    for (int i = 0; i < 3; i++) d.step();
    CHECK(d.paws() == "left_down1 right_down3" && d.letters().empty());
    for (int i = 0; i < 6; i++) d.step();
    CHECK(d.paws() == "left_up right_up");
    d.rest(130);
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
    CHECK(d.paws("cheese") == "left_mid1 right_up" && d.paws("russian") == "left_up right_up");
    d.step();
    CHECK(d.paws("cheese") == "left_down1 right_up" && d.paws("russian") == "left_mid1 right_up" && d.paws("ragdoll") == "left_up right_up");
    d.step();
    CHECK(d.paws("russian") == "left_down1 right_up" && d.paws("ragdoll") == "left_mid1 right_up");
    nk_set_cats(d.core, 1 << NK_RAGDOLL); // alone there is nobody to wait for
    d.rest(1);
    d.tap(2);
    d.step();
    CHECK(d.paws("ragdoll") == "left_up right_mid3");
}
static void onlyTheBodyMovesAndSoonStops() {
    Desk d;
    nk_set_cats(d.core, 1);
    d.step();
    NkSprite base = d.find("scene/keyboard/base.png");
    float still = d.find("scene/cheese/body.png").ty, lowest = still, jump = 0, last = still;
    for (int i = 0; i < 600; i++) { // ten a second
        if (i % 6 == 0) d.press();
        else d.step();
        NkSprite now = d.find("scene/keyboard/base.png");
        CHECK(now.tx == base.tx && now.ty == base.ty && now.a == 1 && now.d == 1);
        float y = d.find("scene/cheese/body.png").ty;
        lowest = std::max(lowest, y);
        if (i) jump = std::max(jump, std::fabs(y - last));
        last = y;
    }
    CHECK(lowest > still + 2 && lowest < still + 20 && jump < 6);
    for (int i = 0; i < 900; i++) d.press(1 / 15.); // 15 a second for a minute
    int state = NK_LIVELY;
    for (int i = 0; i < 100; i++) state = d.step(); // the last sparkles take a second and a half
    CHECK(state == NK_SLOW && d.paws() == "left_up right_up");
}
static void looksAtThePointer() {
    Desk d;
    nk_set_cats(d.core, 1);
    auto eyes = [&] { // on the face, whatever the body does
        NkSprite e = d.find("scene/cheese/eyes_open.png"), b = d.find("scene/cheese/body.png");
        return e.image ? e.tx - b.tx : 0;
    };
    d.rest(1);
    float ahead = eyes(), last = ahead, jump = 0;
    nk_pointer(d.core, 5000, 300);
    CHECK(d.step() == NK_LIVELY);
    for (int i = 0; i < 60; i++) {
        d.step();
        if (!d.shows("scene/cheese/eyes_open.png")) continue; // a blink
        jump = std::max(jump, std::fabs(eyes() - last));
        last = eyes();
    }
    CHECK(last > ahead + 3 && last < ahead + 8 && jump < 2.5f);
    nk_pointer(d.core, -5000, 300);
    for (int i = 0; i < 90; i++) d.step();
    CHECK(eyes() < ahead - 3 || !d.shows("scene/cheese/eyes_open.png"));
}
static void excitedAfterFiveFastSeconds() {
    Desk d;
    for (int i = 0; i < 40; i++) d.press(0.1);
    CHECK(!d.shows("fx/sparkle.png"));
    for (int i = 0; i < 15; i++) d.press(0.1);
    CHECK(d.shows("fx/sparkle.png") && d.shows("scene/russian/eyes_joy.png") && d.shows("scene/russian/mouth_joy.png"));
}
static void fallsAsleepInOrderAndWakesFast() {
    Desk d;
    d.rest(115);
    CHECK(!d.shows("scene/ragdoll/asleep.png"));
    d.rest(20);
    CHECK(d.shows("scene/ragdoll/asleep.png") && !d.shows("scene/ragdoll/body.png") && d.paws("ragdoll").empty());
    CHECK(!d.shows("scene/cheese/asleep.png") && nk_purring(d.core));
    d.rest(120);
    CHECK(d.shows("scene/cheese/asleep.png") && !d.shows("scene/russian/asleep.png"));
    d.rest(120);
    CHECK(d.shows("scene/russian/asleep.png"));
    d.tap(0);
    CHECK(d.step() == NK_LIVELY);
    int awake = 0;
    for (const char *b : {"cheese", "russian", "ragdoll"}) awake += d.paws(b) == "left_mid1 right_up";
    CHECK(awake == 1); // one jumps up and presses at once, the others follow
    for (int i = 0; i < 30; i++) d.step();
    for (const char *b : {"cheese", "russian", "ragdoll"}) CHECK(d.shows(std::string("scene/") + b + "/body.png"));
}
static void yawnsWhileResting() {
    Desk d;
    bool yawned = false;
    for (int i = 0; i < 60 * 19; i++) { d.step(); CHECK(!d.shows("scene/cheese/mouth_joy.png")); }
    for (int i = 0; i < 60 * 40; i++) d.step(), yawned = yawned || d.shows("scene/cheese/mouth_joy.png") || d.shows("scene/russian/mouth_joy.png") || d.shows("scene/ragdoll/mouth_joy.png");
    CHECK(yawned);
}
static void pettingMakesHeartsAndASound() {
    Desk d;
    CHECK(nk_next_sound(d.core) == nullptr);
    nk_pet(d.core, NK_RUSSIAN);
    d.step();
    CHECK(d.shows("fx/heart.png") && d.shows("scene/russian/eyes_joy.png"));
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
            CHECK(d.shows(std::string("scene/") + names[b] + "/body.png") == bool(mask >> b & 1));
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
        CHECK(d.paws() == "left_up right_up" && d.shows("scene/keyboard/key1_up.png") && d.shows("scene/cheese/eyes_blink.png") && !d.shows("scene/cheese/eyes_open.png"));
    }
    CHECK(d.count() == 0);
    d.rest(60);
    CHECK(d.shows("scene/russian/eyes_blink.png") && !d.shows("scene/russian/mouth_joy.png")); // no yawns meanwhile
    nk_set_private(d.core, 0);
    d.press();
    CHECK(d.count() == 1);
}
static void lettersPopUpAndAreGone() {
    Desk d;
    d.tap(1, "ㅎ"), d.step();
    d.tap(2, "ㅏ"), d.step();
    d.tap(0), d.step(); // nothing to show
    CHECK(d.letters() == "ㅎㅏ");
    for (int i = 0; i < 20; i++) CHECK(d.step() == NK_LIVELY);
    for (int i = 0; i < 20; i++) d.step();
    CHECK(d.letters().empty());
    for (int i = 0; i < 60; i++) d.tap(0, "A"), d.step(1 / 60.);
    CHECK(d.letters().size() == 16); // never more than that at a time
    nk_set_private(d.core, 1);
    CHECK(d.letters().empty());      // gone at once, and nothing new
    d.tap(0, "A"), d.step();
    CHECK(d.letters().empty());
    nk_set_private(d.core, 0);
    d.tap(0, "A"), d.step();
    nk_set_letters(d.core, 0);
    CHECK(d.letters().empty());
    d.tap(0, "A"), d.step();
    CHECK(d.letters().empty() && d.count() == 65);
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
    clickTapsWithBothPaws();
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
