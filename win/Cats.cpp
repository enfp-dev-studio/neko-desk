#include "App.h"

#include <dwmapi.h>
#include <shellscalingapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>

namespace {
constexpr double kSizes[] = {0.75, 1, 1.4};
constexpr int kSlowFrame = 40, kHiddenFrame = 250; // ms, while nothing moves quickly; a key press does not wait for them

MONITORINFO monitorAt(POINT p, DWORD otherwise, double *dpi = nullptr) {
    HMONITOR monitor = MonitorFromPoint(p, otherwise);
    MONITORINFO info{};
    info.cbSize = sizeof info;
    GetMonitorInfoW(monitor, &info);
    if (dpi) {
        UINT x = 96, y = 96;
        GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &x, &y);
        *dpi = x;
    }
    return info;
}
std::vector<NkRect> allScreens() {
    std::vector<NkRect> screens;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR, HDC, RECT *r, LPARAM list) {
        reinterpret_cast<std::vector<NkRect> *>(list)->push_back({double(r->left), double(r->top), double(r->right - r->left), double(r->bottom - r->top)});
        return TRUE;
    }, LPARAM(&screens));
    return screens;
}
} // namespace

void Cats::start() {
    core = nk_create(GetTickCount() | 1);
    pictures->describe(core);
    nk_load_today(core, settings::get(L"day", 0), settings::get(L"dayCount", 0));
    nk_set_rest_speed(core, launch.speed);
    nk_set_cats(core, settings::cats());
    nk_set_letters(core, settings::get(L"letters", 1));

    WNDCLASSW type{};
    type.lpfnWndProc = proc;
    type.hInstance = GetModuleHandleW(nullptr);
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.lpszClassName = L"NekoDeskCats";
    RegisterClassW(&type);
    window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, type.lpszClassName, L"Neko Desk",
                             WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, type.hInstance, this);

    started = seconds();
    layOut();
    applySettings();
    ShowWindow(window, SW_SHOWNOACTIVATE);

    if (launch.script.empty()) {
        // Keys (page 1, usage 6) and clicks (usage 2), whichever app is in front.
        RAWINPUTDEVICE devices[] = {{1, 6, RIDEV_INPUTSINK, window}, {1, 2, RIDEV_INPUTSINK, window}};
        check(RegisterRawInputDevices(devices, 2, sizeof *devices) ? S_OK : HRESULT_FROM_WIN32(GetLastError()), L"Raw Input");
        watchPasswordFields(window, PRIVATE);
    } else {
        script = nk_script(launch.script.c_str());
    }
    hurry = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    clock = std::thread([this] { // a thread of its own, so the cats keep moving while a menu is open
        for (;;) {
            const int ms = wait;
            if (ms && WaitForSingleObject(hurry, DWORD(ms)) == WAIT_OBJECT_0) continue; // the next frame comes with the screen's
            if (!ms && FAILED(DwmFlush())) Sleep(16);
            if (!pending.exchange(true)) PostMessageW(window, FRAME, 0, LPARAM(seconds() * 1e6)); // the main thread may be late for it
        }
    });
    clock.detach();
}

void Cats::applySettings() {
    nk_set_cats(core, settings::cats());
    nk_set_letters(core, settings::get(L"letters", 1));
    LONG_PTR style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    SetWindowLongPtrW(window, GWL_EXSTYLE, settings::get(L"clickThrough", 0) ? style | WS_EX_TRANSPARENT : style & ~LONG_PTR(WS_EX_TRANSPARENT));
    nextCheck = 0;
    tick();
    layOut();
}

// ── Place ──

RECT Cats::content() const {
    NkRect c = nk_content(core);
    return {corner.x + LONG(c.x * scale), corner.y + LONG(c.y * scale), corner.x + LONG((c.x + c.w) * scale), corner.y + LONG((c.y + c.h) * scale)};
}

void Cats::layOut() {
    double dpi;
    POINT last;
    NkRect c = nk_content(core);
    if (settings::place(last)) {
        monitorAt(last, MONITOR_DEFAULTTONEAREST, &dpi);
        scale = nk_points_per_px() * kSizes[settings::size()] * dpi / 96;
        place = keepOnScreen(last);
    } else {
        RECT work = monitorAt({0, 0}, MONITOR_DEFAULTTOPRIMARY, &dpi).rcWork;
        scale = nk_points_per_px() * kSizes[settings::size()] * dpi / 96;
        place = {work.right - LONG(c.w * scale / 2 + 20 * dpi / 96), work.bottom - LONG(4 * dpi / 96)};
    }
    corner = {place.x - std::lround((c.x + c.w / 2) * scale), place.y - std::lround((c.y + c.h) * scale)};
    double left = monitorAt(place, MONITOR_DEFAULTTONEAREST).rcMonitor.left;
    for (const NkRect &s : allScreens()) // another screen may go on where one ends
        if (s.y < place.y && place.y <= s.y + s.h) left = std::min(left, s.x);
    nk_set_left(core, (left - corner.x) / scale);
    painter.resize(int(std::ceil(nk_scene_width(core) * scale)), int(std::ceil(nk_scene_height(core) * scale)), scale);
    painter.draw(core, window, corner);
}

POINT Cats::keepOnScreen(POINT p) const {
    const std::vector<NkRect> screens = allScreens();
    NkRect c = nk_content(core);
    double w = c.w * scale, h = c.h * scale, x = p.x - w / 2, y = p.y - h;
    nk_keep_on_screen(&x, &y, w, h, screens.data(), int(screens.size()));
    return {std::lround(x + w / 2), std::lround(y + h)};
}

/// Another app fills the whole screen the cats are on.
bool Cats::covered() const {
    HWND front = GetForegroundWindow();
    wchar_t name[32] = L"";
    RECT r;
    if (!front || front == window || !GetWindowRect(front, &r)) return false;
    GetClassNameW(front, name, 32);
    if (!wcscmp(name, L"Progman") || !wcscmp(name, L"WorkerW")) return false; // the desktop itself
    if (IsZoomed(front) && GetWindowLongPtrW(front, GWL_STYLE) & WS_THICKFRAME) return false; // only large, with the taskbar out of its way
    RECT screen = monitorAt(place, MONITOR_DEFAULTTONEAREST).rcMonitor;
    return r.left <= screen.left && r.top <= screen.top && r.right >= screen.right && r.bottom >= screen.bottom;
}

// ── Mouse ── Windows itself lets clicks through where the picture is empty.

D2D1_POINT_2F Cats::scenePoint(POINT p) const { return {float((p.x - corner.x) / scale), float((p.y - corner.y) / scale)}; }

void Cats::drag() {
    POINT mouse;
    GetCursorPos(&mouse);
    LONG dx = mouse.x - pressMouse.x, dy = mouse.y - pressMouse.y;
    if (!dragging && std::hypot(dx, dy) < 4) return;
    dragging = true;
    corner = {corner.x + pressPlace.x + dx - place.x, corner.y + pressPlace.y + dy - place.y};
    place = {pressPlace.x + dx, pressPlace.y + dy};
    SetWindowPos(window, nullptr, corner.x, corner.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void Cats::release() {
    if (!pressing) return;
    pressing = false;
    ReleaseCapture();
    if (dragging) {
        settings::setPlace(keepOnScreen(place));
        layOut();
    } else {
        D2D1_POINT_2F p = scenePoint(pressMouse);
        int breed = nk_hit(core, p.x, p.y);
        if (breed >= 0) nk_pet(core, breed);
        tick();
    }
}

// ── Keys ──

void Cats::key(const RAWKEYBOARD &k) {
    if (k.MakeCode == KEYBOARD_OVERRUN_MAKE_CODE || k.VKey >= 0xFF || k.Flags & RI_KEY_E1) return; // not a key; pause
    int scan = k.MakeCode & 0x7F, e0 = k.Flags & RI_KEY_E0 ? 1 : 0;
    if (!k.MakeCode) { // some on-screen keyboards send only the virtual key
        UINT full = MapVirtualKeyW(k.VKey, MAPVK_VK_TO_VSC_EX);
        scan = full & 0x7F;
        e0 = (full & 0xFF00) == 0xE000;
    }
    size_t which = size_t(scan | e0 << 7);
    bool isDown = !(k.Flags & RI_KEY_BREAK);
    bool wasDown = down[which].on;
    down[which] = {isDown, k.VKey, seconds()};
    if (isDown == wasDown) return;
    const char *name = nk_key_name_for_windows(scan, e0);
    std::string shows;
    if (isDown && settings::get(L"letters", 1)) shows = name ? name : typedBy(scan, e0, down[0x2A].on || down[0x36].on);
    nk_key(core, nk_key_for_windows(core, scan, e0), isDown, shows.empty() ? nullptr : shows.c_str());
    answer();
}

/// Nobody tells about keys that come up on the lock screen, at a question of the system or in an administrator's window. So
/// ask about those that seem to be held; Windows calls them up in all of these places.
void Cats::letGo() {
    for (size_t which = 0; which < down.size(); which++) {
        Held &k = down[which];
        if (!k.on || seconds() - k.heard < 1.5 || GetAsyncKeyState(k.key) < 0) continue;
        k = {};
        nk_key(core, nk_key_for_windows(core, int(which & 0x7F), int(which >> 7)), 0, nullptr);
    }
}

// ── Time ──

void Cats::tick() {
    double now = seconds();
    if (script) nk_script_play(script, core, now - started);
    else if (POINT mouse; GetCursorPos(&mouse)) { // not while the lock screen has it
        D2D1_POINT_2F p = scenePoint(mouse);
        nk_look(core, p.x, p.y);
    }
    int state = nk_tick(core, now);
    if (now > nextSave) save();
    if (now > nextCheck) {
        nextCheck = now + 1;
        letGo();
        bool hide = settings::get(L"hideFullscreen", 1) && covered();
        if (hide != hidden) {
            hidden = hide;
            ShowWindow(window, hide ? SW_HIDE : SW_SHOWNOACTIVATE);
        }
    }
    show(state);
}

/// To a key or a click, between two frames.
void Cats::answer() {
    if (!hidden) show(nk_answer(core, seconds()));
}

void Cats::show(int state) {
    painter.draw(core, window, corner); // also behind a full screen, or the last letter would stay in the picture
    updateSounds(core, !hidden);
    const int next = hidden ? kHiddenFrame : state == NK_LIVELY ? 0 : kSlowFrame;
    if (wait.exchange(next) && !next) SetEvent(hurry);
}

int64_t Cats::today(int *day) {
    int64_t count;
    int d = nk_today(core, &count);
    if (day) *day = d;
    return count;
}
void Cats::save() {
    nextSave = seconds() + 10;
    int day;
    int64_t count = today(&day);
    if (count == saved) return;
    saved = count;
    settings::set(L"day", day);
    settings::set(L"dayCount", int(count));
}

LRESULT CALLBACK Cats::proc(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) {
        auto *cats = static_cast<Cats *>(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams);
        cats->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, LONG_PTR(cats));
    }
    auto *cats = reinterpret_cast<Cats *>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return cats ? cats->handle(message, w, l) : DefWindowProcW(window, message, w, l);
}

LRESULT Cats::handle(UINT message, WPARAM w, LPARAM l) {
    static const UINT taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated"), reopened = RegisterWindowMessageW(L"NekoDeskReopened");
    POINT mouse{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    switch (message) {
    case FRAME:
        pending = false;
        if (double beat = double(l) / 1e6; wait || beat - lastBeat > 1.0 / 60 - 0.004) { // 60 a second even on faster screens
            lastBeat = beat;
            tick();
        }
        return 0;
    case WM_INPUT: {
        RAWINPUT input;
        UINT size = sizeof input;
        if (GetRawInputData(HRAWINPUT(l), RID_INPUT, &input, &size, sizeof(RAWINPUTHEADER)) == UINT(-1)) break;
        if (input.header.dwType == RIM_TYPEKEYBOARD) key(input.data.keyboard);
        else if (input.header.dwType == RIM_TYPEMOUSE && input.data.mouse.usButtonFlags & (RI_MOUSE_LEFT_BUTTON_DOWN | RI_MOUSE_RIGHT_BUTTON_DOWN)) {
            nk_click(core);
            answer();
        }
        break;
    }
    case PRIVATE:
        isPrivate = w != 0;
        nk_set_private(core, isPrivate);
        return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_LBUTTONDOWN:
        ClientToScreen(window, &mouse);
        pressing = true;
        dragging = false;
        pressMouse = mouse;
        pressPlace = place;
        SetCapture(window);
        return 0;
    case WM_MOUSEMOVE:
        if (pressing) drag();
        else nk_hover(core, mouse.x / scale, mouse.y / scale);
        return 0;
    case WM_LBUTTONUP:
        if (pressing) drag(); // the last bit of the way
        [[fallthrough]];
    case WM_CAPTURECHANGED: release(); return 0;
    case WM_RBUTTONUP:
        ClientToScreen(window, &mouse);
        onMenu(mouse);
        return 0;
    case TRAY: onTray(w, l); return 0;
    case WM_DPICHANGED:
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
        if (!pressing) layOut();
        return 0;
    case WM_QUERYENDSESSION: save(); return TRUE;
    case WM_CLOSE:
        save();
        PostQuitMessage(0);
        return 0;
    }
    if (message == taskbarCreated) onTaskbar();
    if (message == reopened) onReopened();
    return DefWindowProcW(window, message, w, l);
}
