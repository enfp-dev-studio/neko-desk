// Neko Desk for Windows 10 (1809) or later. The core decides everything the cats do; this draws them and listens.
#pragma once
#define NOMINMAX
#include "../core/neko.h"

#include <windows.h>

#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <array>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

using Microsoft::WRL::ComPtr;

// Test and filming options. Without them the app runs exactly the same way, only with real keys.
//   --script <file>   keys and petting on a timeline (see nk_script in core/neko.h)
//   --speed <n>       resting time runs n times faster
//   --lang ko|en|ja   instead of the system language
struct Options {
    std::string script;
    double speed = 1;
    int language = NK_EN;
};
extern Options launch;

void check(HRESULT hr, const wchar_t *what); // tells the user and quits when something the app cannot do without fails
std::wstring wide(const std::string &utf8);
std::wstring text(int id);
struct Resource { const uint8_t *data; DWORD size; };
Resource resource(const std::string &path); // a file from assets/, inside the program
double seconds();

// ── Settings.cpp ── saved under HKEY_CURRENT_USER\Software\enfpdev\Neko Desk
namespace settings {
int get(const wchar_t *name, int otherwise);
void set(const wchar_t *name, int value);
inline int cats() { int c = get(L"cats", 1) & 7; return c ? c : 1; } // one bit per breed
inline int size() { int s = get(L"size", 1); return s < 0 || s > 2 ? 1 : s; }
bool place(POINT &p); // bottom centre of the keyboard on the desktop; false until the cats are moved
void setPlace(POINT p);
bool openAtLogin();
void setOpenAtLogin(bool on);
} // namespace settings

// ── Pictures.cpp ──
struct Pictures {
    ComPtr<IWICImagingFactory> wic;
    ComPtr<ID2D1Factory> d2d;
    ComPtr<IDWriteFactory> write;

    Pictures();
    ComPtr<IDWriteTextLayout> line(const std::wstring &words, float size, DWRITE_FONT_WEIGHT weight, float room);
    void describe(NekoCore *core);
    ComPtr<IWICBitmapSource> load(const std::string &path);
    ComPtr<IWICBitmap> card(int64_t count); // the square picture of today's kneads
    std::vector<uint8_t> png(IWICBitmap *picture);
    HBITMAP forWindow(IWICBitmapSource *picture, int side);
};
extern Pictures *pictures;

struct Shown {
    ComPtr<ID2D1Bitmap> bitmap;
    UINT w = 0, h = 0; // of the picture as shipped
};
void drawSprites(ID2D1RenderTarget *target, NekoCore *core, const std::function<Shown(int)> &picture, const D2D1_MATRIX_3X2_F &place);

// Draws the core's list into a see-through window. Of the pictures only those in use, and the last few, are open.
class Painter {
public:
    void resize(int w, int h, double scale); // scene px -> window px
    void draw(NekoCore *core, HWND window, POINT at);
    ~Painter();

private:
    struct Read { // a picture at the size it has on screen
        int image = 0;
        double scale = 0;
        UINT w = 0, h = 0, across = 0, down = 0;
        std::vector<uint8_t> pixels;
    };
    struct Open {
        Shown shown;
        size_t bytes;
        uint64_t used;
    };
    static constexpr size_t kRoom = 96 << 20; // what stays open
    static Read read(Pictures &from, int image, double scale);
    void connect();
    void keep(const Read &read);
    void takeIn();                 // what has been read meanwhile
    void prepare(NekoCore *core);  // has the pictures for the frames to come read in the background
    Shown picture(int image);
    ComPtr<ID2D1DCRenderTarget> target;
    std::map<int, Open> open;
    std::set<int> coming;
    size_t bytes = 0;
    uint64_t uses = 0;
    std::thread reader;
    std::mutex turn; // for the four below
    std::condition_variable more;
    std::deque<std::pair<int, double>> wanted; // picture, scale
    std::vector<Read> ready;
    bool over = false;
    HDC memory = nullptr;
    HBITMAP canvas = nullptr;
    int width = 0, height = 0;
    double scale = 0, made = 0;
};

// ── Letters.cpp ── what a key types in the window in front, in UTF-8; empty when that is nothing to see
std::string typedBy(int scan, int e0, bool shift);
std::string typedBy(int scan, int e0, bool shift, HKL layout, bool korean);

// ── Sounds.cpp ──
void updateSounds(NekoCore *core, bool audible);

// ── Password.cpp ── asks UI Automation whether the focused field is for a password, and posts `message` when that changes
void watchPasswordFields(HWND window, UINT message);

// ── Cats.cpp ──
class Cats {
public:
    HWND window = nullptr;
    bool isPrivate = false;
    std::function<void(POINT)> onMenu;
    std::function<void(WPARAM, LPARAM)> onTray;
    std::function<void()> onReopened, onTaskbar;

    void start();
    void applySettings();
    void save();
    int64_t today(int *day = nullptr);
    RECT content() const; // on the desktop
    static constexpr UINT TRAY = WM_APP + 1;

private:
    enum : UINT { FRAME = WM_APP + 2, PRIVATE };
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle(UINT, WPARAM, LPARAM);
    void layOut();
    void key(const RAWKEYBOARD &);
    void letGo();
    void tick();
    void answer();
    void show(int state);
    void drag();
    void release();
    bool covered() const;
    POINT keepOnScreen(POINT) const;
    D2D1_POINT_2F scenePoint(POINT) const;

    NekoCore *core = nullptr;
    NkScript *script = nullptr;
    Painter painter;
    double scale = 1, started = 0, lastBeat = 0, nextSave = 0, nextCheck = 0;
    POINT place{};  // bottom centre of the content, on the desktop
    POINT corner{}; // top left of the window
    bool hidden = false, pressing = false, dragging = false;
    POINT pressMouse{}, pressPlace{};
    struct Held { bool on = false; USHORT key = 0; double heard = 0; }; // `heard`: when it last said so, repeats included
    std::array<Held, 256> down; // real keys, only while they are held: to leave out repeats, and for `letGo`
    int64_t saved = -1;
    std::thread clock;
    std::atomic<int> wait{40}; // ms until the next frame; 0 follows the screen
    std::atomic<bool> pending{false};
    HANDLE hurry = nullptr;
};

// ── Panels.cpp ── the greeting, today's card, the phone page, the about window
void showGreeting(Cats &cats);
void showToday(Cats &cats);
void showPhone();
void showAbout();
bool panelMessage(MSG &message); // Tab, Enter and Escape in those windows
void openLink(const char *url);
