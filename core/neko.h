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

typedef struct { float x, y; } NkPoint;
enum { NK_FILL = -1, NK_LINE = -2, NK_TEXT = -3 };

// One thing to draw, over everything before it.
// A picture: its top `rows` pixel rows through the matrix [a c tx; b d ty] (picture px -> scene px).
// NK_FILL or NK_LINE in place of a picture: a curve given as points in scene units, close enough together to join with
// straight pieces. It has `paths` parts, part i ending before points[ends[i]]. A fill closes every part and leaves holes
// where they overlap (even-odd); a line has round ends and joins.
// NK_TEXT: a word or two in the system's bold letters, the middle of its capitals at (tx, ty) and turned and sized by the matrix.
typedef struct {
    int image;
    float rows, a, b, c, d, tx, ty, alpha;
    const NkPoint *points;
    const int *ends;
    int paths;
    float width;    // of a line; of text, its size
    uint32_t color; // 0xRRGGBB
    const char *text; // UTF-8
} NkSprite;

NekoCore *nk_create(uint32_t seed);
void nk_destroy(NekoCore *);

// Pictures. The app loads each path (relative to assets/) and hands back its size and alpha channel.
int nk_image_count(void);
const char *nk_image_path(int image);
void nk_set_image(NekoCore *, int image, int w, int h, const uint8_t *alpha, int stride);

double nk_scene_width(void);
double nk_scene_height(void);
double nk_points_per_px(void);        // at normal size
NkRect nk_content(const NekoCore *);  // tray and seated cats, without the headroom above

void nk_set_cats(NekoCore *, int mask); // bit per breed, at least one
void nk_set_rest_speed(NekoCore *, double speed);

// Keys. An app turns each key code into a spot on the cats' keyboard at once and forgets the code. The core keeps a
// spot only while its key is down and never writes, logs or lists what was typed.
enum { NK_SPOT_NONE = -1, NK_SPOTS = 35 };
enum { NK_ANSI, NK_ISO, NK_JIS };                    // how the real keyboard is built
int nk_spot_for_mac(int keycode, int keyboard);      // virtual key code; NK_SPOT_NONE for volume keys and the like
int nk_spot_for_windows(int scancode, int e0);       // set 1 scan code, with or without the E0 prefix
const char *nk_key_name_for_mac(int keycode, int keyboard); // what to show for a key that types no letter, or NULL
const char *nk_key_name_for_windows(int scancode, int e0);
// Leave out the repeats of a held key. `shows` floats up on a keycap and is dropped with it; NULL shows nothing.
void nk_key(NekoCore *, int spot, int down, const char *shows);
void nk_set_letters(NekoCore *, int on);             // whether they do; they do to begin with
void nk_release_keys(NekoCore *);                    // after losing track of which keys are down
void nk_set_private(NekoCore *, int on);             // a password is being typed: eyes shut, no key moves

// The person's own mouse, wherever it is on the desktop. Used the same way: only for what the cats do next.
enum { NK_LEFT, NK_RIGHT };
void nk_mouse(NekoCore *, double x, double y);        // 0..1 from the top left of all the screens together
void nk_mouse_button(NekoCore *, int button, int down);
void nk_mouse_wheel(NekoCore *, double notches);      // away from the person is positive

// Seconds since the hands last did something with the keys, or with the mouse.
enum { NK_KEYS, NK_MOUSE };
double nk_rested(const NekoCore *, int hand);

int nk_tick(NekoCore *, double now); // returns NK_STILL, NK_SLOW or NK_LIVELY
int nk_sprites(NekoCore *, const NkSprite **out);

// Pointer over the cats' window, in scene units.
int nk_hit(const NekoCore *, double x, double y);
void nk_hover(NekoCore *, double x, double y); // rubbing a cat pets it
void nk_pet(NekoCore *, int breed);

// Sounds to start since the last call (path relative to assets/), or NULL.
const char *nk_next_sound(NekoCore *);
int nk_purring(const NekoCore *);

// Kneads counted for one local day (yyyymmdd); starts again from zero when the day changes.
void nk_load_today(NekoCore *, int day, int64_t count);
int nk_today(const NekoCore *, int64_t *count);

// Every cat awake, smiling and kneading: the picture on the daily card.
void nk_pose_for_card(NekoCore *);

// Nearest place for a w*h box that is fully on one of the screens.
void nk_keep_on_screen(double *x, double *y, double w, double h, const NkRect *screens, int count);

// Scripted input for tests and filming. Lines:
//   type <at s> <per second> <text>    \n is enter, \b is backspace
//   keys <from s> <to s> <per second>  any words
//   private <from s> <to s>            a password field
//   pet <at s> <breed>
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
