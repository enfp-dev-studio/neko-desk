// Neko Desk core: decides what the cats do and where every picture goes.
// The macOS and Windows apps feed it key counts and pointer positions, then draw the list it returns.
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

// Draws the top `rows` pixel rows of a picture through the matrix [a c tx; b d ty] (picture px -> scene px).
typedef struct { int image; float rows, a, b, c, d, tx, ty, alpha; } NkSprite;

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

// `downs` and `ups` are how many times any key went down or up since the last tick. Nothing says which key.
// Returns NK_STILL, NK_SLOW or NK_LIVELY.
int nk_tick(NekoCore *, double now, int downs, int ups);
int nk_sprites(NekoCore *, const NkSprite **out);

// Pointer, in scene units.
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

// Scripted input for tests and filming. Lines: "keys <from s> <to s> <per second>" or "pet <at s> <breed>".
typedef struct NkScript NkScript;
NkScript *nk_script(const char *text);
int64_t nk_script_keys(const NkScript *, double t); // presses up to t
int nk_script_pet(NkScript *, double t);            // breed to pet now, or -1

// Words shown by the apps, UTF-8.
enum { NK_KO, NK_EN, NK_JA, NK_LANGUAGES };
enum {
    NK_T_CHEESE, NK_T_RUSSIAN, NK_T_RAGDOLL, NK_T_CATS, NK_T_SIZE, NK_T_SMALL, NK_T_NORMAL, NK_T_LARGE,
    NK_T_CLICK_THROUGH, NK_T_HIDE_FULLSCREEN, NK_T_SOUND, NK_T_OPEN_AT_LOGIN, NK_T_TODAY, NK_T_PHONE,
    NK_T_UPDATES, NK_T_ABOUT, NK_T_QUIT, NK_T_CARD_TITLE, NK_T_CARD_UNIT, NK_T_CARD_FOOT, NK_T_CARD_QR,
    NK_T_SAVE, NK_T_COPY, NK_T_COPIED, NK_T_PHONE_TITLE, NK_T_PHONE_BODY, NK_T_PHONE_OPEN, NK_T_ABOUT_TAGLINE,
    NK_T_VERSION, NK_T_ABOUT_PRIVACY, NK_T_ABOUT_ART, NK_T_ABOUT_SOURCE, NK_T_HELLO_TITLE, NK_T_HELLO_BODY,
    NK_T_HELLO_OK, NK_T_CLOSE, NK_TEXTS
};
int nk_language(const char *code); // "ko-KR" -> NK_KO; anything unknown is English
const char *nk_text(int language, int text);

#ifdef __cplusplus
}
#endif
