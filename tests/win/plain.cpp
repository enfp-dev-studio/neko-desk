// A window that does next to nothing: what the time from a key to the screen is on this computer without the cats.
// It listens the way the app does and changes from one colour to another, in the left half as soon as a key goes down, and in the
// right half with the next frame of the screen, which is when the keys of the cats begin to go down.
//   plain.exe <left> <top>    120 x 60, until its window is closed
#include <windows.h>

#include <dwmapi.h>

#include <algorithm>
#include <cstdlib>

namespace {
constexpr int W = 120, H = 60;
POINT at;
HDC canvas;
DWORD *pixels;
bool down;
int shown[2];

void paint(HWND window, int half) {
    shown[half] ^= 1;
    for (int y = 0; y < H; y++) std::fill_n(pixels + y * W + half * W / 2, W / 2, shown[half] ? 0xFF2060E0 : 0xFFE0A020);
    SIZE size{W, H};
    POINT from{};
    BLENDFUNCTION how{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(window, nullptr, &at, &size, canvas, &from, 0, &how, ULW_ALPHA);
}
LRESULT CALLBACK proc(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_CLOSE) PostQuitMessage(0);
    if (message == WM_INPUT) {
        RAWINPUT in;
        UINT size = sizeof in;
        GetRawInputData(HRAWINPUT(l), RID_INPUT, &in, &size, sizeof in.header);
        const bool was = down;
        down = !(in.data.keyboard.Flags & RI_KEY_BREAK);
        if (down && !was) {
            paint(window, 0);
            DwmFlush();
            paint(window, 1);
        }
    }
    return DefWindowProcW(window, message, w, l);
}
} // namespace

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    if (__argc < 3) return 2;
    SetProcessDPIAware();
    at = {std::atoi(__argv[1]), std::atoi(__argv[2])};
    WNDCLASSW type{};
    type.lpfnWndProc = proc;
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = L"NekoDeskPlain";
    RegisterClassW(&type);
    HWND window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, type.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, type.hInstance, nullptr);
    BITMAPINFO about{};
    about.bmiHeader = {sizeof about.bmiHeader, W, -H, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    canvas = CreateCompatibleDC(nullptr);
    SelectObject(canvas, CreateDIBSection(canvas, &about, DIB_RGB_COLORS, reinterpret_cast<void **>(&pixels), nullptr, 0));
    paint(window, 0);
    paint(window, 1);
    ShowWindow(window, SW_SHOWNOACTIVATE);
    RAWINPUTDEVICE keys{1, 6, RIDEV_INPUTSINK, window};
    if (!RegisterRawInputDevices(&keys, 1, sizeof keys)) return 1;
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) DispatchMessageW(&m);
}
