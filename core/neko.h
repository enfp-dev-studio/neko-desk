// Neko Desk core: decides what the cats do and where every picture goes.
// The macOS and Windows apps feed it key and pointer positions, then draw the list it returns.
// Scene units are art pixels, origin top-left, y down.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct NekoCore NekoCore;

enum { NK_CHEESE, NK_RUSSIAN, NK_RAGDOLL, NK_BREEDS };
enum { NK_HIT_NONE = -2, NK_HIT_KEYBOARD = -1 }; // 0.. = breed
enum { NK_STILL, NK_SLOW, NK_LIVELY };           // how often the scene needs redrawing

typedef struct { double x, y, w, h; } NkRect;

enum { NK_TEXT = -1 };

// One thing to draw, over everything before it: a picture, through the matrix [a c tx; b d ty] (picture px -> scene px), or,
// with NK_TEXT in place of a picture, a word in the system's bold letters. The middle of its capitals lands on (tx, ty).
typedef struct {
    int image;
    float a, b, c, d, tx, ty, alpha;
    const char *text; // UTF-8; good until the next call that changes something
    float size;       // of the letters, before the matrix
    uint32_t color;   // 0xRRGGBB
} NkSprite;

NekoCore *nk_create(uint32_t seed);
void nk_destroy(NekoCore *);

// Pictures, by paths relative to assets/. There is one of a whole cat for everything it does, too many to keep them all open:
// the app opens one when it is drawn, and better a little before.
int nk_image_count(void);
const char *nk_image_path(int image);
int nk_shape_count(void); // the first so many: the app opens these at the start, and hands over their size and alpha channel
void nk_set_image(NekoCore *, int image, int w, int h, const uint8_t *alpha, int stride);
int nk_soon(NekoCore *, const int **images); // what the next frames will show or may, the nearest first; good until the next call

double nk_scene_width(const NekoCore *);  // the fewer cats there are, the smaller
double nk_scene_height(const NekoCore *);
double nk_points_per_px(void);        // at normal size
NkRect nk_content(const NekoCore *);  // cats and keyboards, without the room around them

void nk_set_cats(NekoCore *, int mask); // bit per breed, at least one
void nk_set_left(NekoCore *, double x);  // where the screen ends on the left, in the scene: no letter goes beyond
void nk_set_rest_speed(NekoCore *, double speed);

// Keys. Every cat has three large ones, in one keyboard for all that are there, and each stands for a part of the real one,
// from left to right. An app turns a key code into one of them at once and forgets the code. The core never writes, logs or
// lists what was typed.
enum { NK_KEY_NONE = -1, NK_KEYS = 9 };              // 0 to 2 are the first cat's from the left, and so on, whoever is there
enum { NK_ANSI, NK_ISO, NK_JIS };                    // how the real keyboard is built
int nk_key_for_mac(const NekoCore *, int keycode, int keyboard); // virtual key code; NK_KEY_NONE for volume keys and the like
int nk_key_for_windows(const NekoCore *, int scancode, int e0);  // set 1 scan code, with or without the E0 prefix
const char *nk_key_name_for_mac(int keycode, int keyboard); // what to show for a key that types no letter, or NULL
const char *nk_key_name_for_windows(int scancode, int e0);
// Leave out the repeats of a held key. `shows` pops up in front of the keyboard and is dropped again; NULL shows nothing.
void nk_key(NekoCore *, int key, int down, const char *shows);
void nk_set_letters(NekoCore *, int on);             // whether they do; they do to begin with
void nk_release_keys(NekoCore *);                    // after losing track of which keys are down; choosing other cats does it, too
void nk_set_private(NekoCore *, int on);             // a password is being typed: eyes shut, no key moves

void nk_click(NekoCore *);                           // of the person's own mouse, wherever it is: a paw taps a key once

int nk_tick(NekoCore *, double now); // returns NK_STILL, NK_SLOW or NK_LIVELY
// Right after a key or a click, without waiting for the next frame: the paw sets out now, and the next frame moves the key.
int nk_answer(NekoCore *, double now);
int nk_sprites(NekoCore *, const NkSprite **out);

// Pointer over the cats' window, in scene units.
int nk_hit(const NekoCore *, double x, double y);
void nk_hover(NekoCore *, double x, double y); // rubbing a cat pets it
void nk_look(NekoCore *, double x, double y);  // wherever the pointer is, also far from the window: sitting cats look there
void nk_pet(NekoCore *, int breed);

// Sounds to start since the last call (path relative to assets/), or NULL.
const char *nk_next_sound(NekoCore *);
int nk_purring(const NekoCore *);

// Presses counted for one local day (yyyymmdd); starts again from zero when the day changes.
void nk_load_today(NekoCore *, int day, int64_t count);
int nk_today(const NekoCore *, int64_t *count);

// Every cat awake, one of them pressing a key: the picture on the daily card.
void nk_pose_for_card(NekoCore *);

// Nearest place for a w*h box that is fully on one of the screens.
void nk_keep_on_screen(double *x, double *y, double w, double h, const NkRect *screens, int count);

// Scripted input for tests and filming. Lines:
//   type <at s> <per second> <text>    \n is enter, \b is backspace
//   keys <from s> <to s> <per second>  any words
//   click <at s>                       a mouse button
//   private <from s> <to s>            a password field
//   pet <at s> <breed>
//   look <at s> <x> <y>                where the pointer is, in scene units
typedef struct NkScript NkScript;
NkScript *nk_script(const char *text);
void nk_script_free(NkScript *);
void nk_script_play(NkScript *, NekoCore *, double t); // everything up to t

// Words shown by the apps, UTF-8.
enum { NK_KO, NK_EN, NK_JA, NK_LANGUAGES };
enum {
    NK_T_CHEESE, NK_T_RUSSIAN, NK_T_RAGDOLL, NK_T_CATS, NK_T_SIZE, NK_T_SMALL, NK_T_NORMAL, NK_T_LARGE,
    NK_T_LETTERS, NK_T_CLICK_THROUGH, NK_T_HIDE_FULLSCREEN, NK_T_SOUND, NK_T_OPEN_AT_LOGIN, NK_T_TODAY, NK_T_PHONE,
    NK_T_UPDATES, NK_T_ABOUT, NK_T_QUIT, NK_T_CARD_TITLE, NK_T_CARD_UNIT, NK_T_CARD_FOOT, NK_T_CARD_QR,
    NK_T_SAVE, NK_T_COPY, NK_T_COPIED, NK_T_PHONE_TITLE, NK_T_PHONE_BODY, NK_T_PHONE_OPEN, NK_T_ABOUT_TAGLINE,
    NK_T_VERSION, NK_T_ABOUT_PRIVACY, NK_T_ABOUT_ART, NK_T_ABOUT_SOURCE, NK_T_HELLO_TITLE, NK_T_HELLO_BODY,
    NK_T_HELLO_OK, NK_T_CLOSE, NK_T_ASK_TITLE, NK_T_ASK_BODY, NK_T_ALLOW, NK_T_LATER, NK_T_SETTINGS_TITLE,
    NK_T_SETTINGS_BODY, NK_T_OPEN_SETTINGS, NK_T_REOPEN, NK_T_ALLOW_MENU, NK_T_PRIVATE_NOW, NK_TEXTS
};
int nk_language(const char *code); // "ko-KR" -> NK_KO; anything unknown is English
const char *nk_text(int language, int text);

// The only pages the apps open, and only from the menu.
#define NK_URL_DOWNLOADS "https://enfp-dev-studio.github.io/neko-desk/"
#define NK_URL_PHONE_APP "https://enfp-dev-studio.github.io/neko-desk/app/?m=menu"

#ifdef __cplusplus
}
#endif
