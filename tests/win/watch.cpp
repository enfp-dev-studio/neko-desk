// Watches parts of the screen frame by frame through desktop duplication, which tells when Windows showed each one.
// The parts are given as <left>,<top>,<width>,<height> with a ; between them.
//   watch.exe <parts> answers <scan code>...
//     presses the keys one by one, and prints the milliseconds to the first change after each; -1 for none
//   watch.exe <parts> refreshes <scan code>...
//     the same, with the number of refreshes of the screen until then, that one included, and what tells so: a line for each,
//     "<ms> <refreshes> <why>". 0 refreshes: nobody can tell how many there were. The last line, "each <ms>", is the time from
//     one to the next, the median of them all
//   watch.exe <parts> typing <presses a second> <seconds> <scan code>...
//     prints how many keys were pressed, when the last one was, and then when the parts changed until a second after that
#define NOMINMAX
#include <windows.h>

#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <dwmapi.h>
#include <timeapi.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace {
void check(HRESULT hr, const char *what) {
    if (SUCCEEDED(hr)) return;
    std::fprintf(stderr, "%s: 0x%08lX\n", what, static_cast<unsigned long>(hr));
    std::exit(1);
}
double seconds(LARGE_INTEGER t) {
    static const double tick = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1.0 / double(f.QuadPart); }();
    return double(t.QuadPart) * tick;
}
double now() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return seconds(t);
}
void press(int scan, bool down) {
    INPUT i{};
    i.type = INPUT_KEYBOARD;
    i.ki.wScan = WORD(scan);
    i.ki.dwFlags = KEYEVENTF_SCANCODE | (down ? 0u : KEYEVENTF_KEYUP);
    if (SendInput(1, &i, sizeof i) != 1) check(HRESULT_FROM_WIN32(GetLastError()), "SendInput");
}

/// Desktop duplication tells only of refreshes that show something new. So this dot in the top left corner is a new one all the
/// time, many times for each refresh: its colour counts them, and tells whether it is alive.
struct Dot {
    std::atomic<bool> on{true};
    std::mutex mutex;
    std::vector<double> handed; // when Windows got each
    std::thread thread{[this] { run(); }};
    ~Dot() { on = false, thread.join(); }

    void run() {
        timeBeginPeriod(1);
        HWND window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, L"STATIC", L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, nullptr, nullptr);
        HDC canvas = CreateCompatibleDC(nullptr);
        BITMAPINFO about{};
        about.bmiHeader = {sizeof about.bmiHeader, 1, -1, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        DWORD *pixel;
        SelectObject(canvas, CreateDIBSection(canvas, &about, DIB_RGB_COLORS, reinterpret_cast<void **>(&pixel), nullptr, 0));
        ShowWindow(window, SW_SHOWNOACTIVATE);
        for (DWORD n = 1; on; n++) {
            *pixel = 0xFF000000 | n;
            POINT at{}, from{};
            SIZE size{1, 1};
            BLENDFUNCTION how{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
            if (!UpdateLayeredWindow(window, nullptr, &at, &size, canvas, &from, 0, &how, ULW_ALPHA)) check(HRESULT_FROM_WIN32(GetLastError()), "the dot");
            {
                std::lock_guard lock(mutex);
                handed.push_back(now());
            }
            for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&m);
            Sleep(1);
        }
        DestroyWindow(window);
        timeEndPeriod(1);
    }
    /// The longest time without a new one.
    double pause(double from, double to) {
        std::lock_guard lock(mutex);
        double last = from, most = 0;
        for (double t : handed)
            if (t > from && t < to) most = std::max(most, t - last), last = t;
        return std::max(most, to - last);
    }
};

/// A refresh of the screen that desktop duplication told of, and what the window manager itself says at that moment.
struct Refresh {
    double at = 0;             // when it was; 0 for none, or only the pointer moved
    UINT together = 0;         // how many there were since the last one, in one
    DWORD dot = 0;
    bool told = false;
    ULONGLONG frame = 0, refresh = 0; // counted by the window manager: pictures it made, and refreshes of the screen
    double period = 0;
    double received = 0, read = 0; // when the copy arrived and when we finished reading it
};

struct Screen {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGIOutputDuplication> copies;
    ComPtr<ID3D11Texture2D> part;
    std::vector<RECT> parts;
    D3D11_BOX box{UINT_MAX, UINT_MAX, 0, 0, 0, 1}; // around all of them
    std::vector<BYTE> last, fresh;
    bool counts = false; // whether to look at the dot and to ask the window manager, too
    Refresh latest;

    explicit Screen(const char *places) {
        ComPtr<IDXGIFactory1> factory;
        ComPtr<IDXGIAdapter1> adapter;
        ComPtr<IDXGIOutput> output;
        ComPtr<IDXGIOutput1> screen;
        check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "DXGI");
        for (UINT i = 0; !output && factory->EnumAdapters1(i, &adapter) == S_OK; i++) adapter->EnumOutputs(0, &output);
        check(output ? S_OK : DXGI_ERROR_NOT_FOUND, "a screen");
        check(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context), "Direct3D");
        check(output.As(&screen), "DXGI 1.2");
        check(screen->DuplicateOutput(device.Get(), &copies), "desktop duplication");
        DXGI_OUTDUPL_DESC whole; // the window of the cats may reach over the edge of the screen, copying may not
        copies->GetDesc(&whole);
        long x, y, w, h;
        for (const char *at = places; at && std::sscanf(at, "%ld,%ld,%ld,%ld", &x, &y, &w, &h) == 4; at = std::strchr(at, ';'), at = at ? at + 1 : at) {
            RECT r{std::max(x, 0L), std::max(y, 0L), std::min(x + w, long(whole.ModeDesc.Width)), std::min(y + h, long(whole.ModeDesc.Height))};
            parts.push_back(r);
            box.left = std::min(box.left, UINT(r.left)), box.top = std::min(box.top, UINT(r.top));
            box.right = std::max(box.right, UINT(r.right)), box.bottom = std::max(box.bottom, UINT(r.bottom));
        }
        check(parts.empty() ? E_INVALIDARG : S_OK, "the parts");
        D3D11_TEXTURE2D_DESC about{};
        about.Width = box.right - box.left;
        about.Height = box.bottom - box.top + 1; // one extra row for the dot, read together with the keys
        about.MipLevels = about.ArraySize = about.SampleDesc.Count = 1;
        about.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        about.Usage = D3D11_USAGE_STAGING;
        about.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        check(device->CreateTexture2D(&about, nullptr, &part), "a place for the copy");
    }
    /// Waits a little for the next frame. When a part looks different in it, tells when it was shown; otherwise 0.
    double changed() {
        latest = {};
        DXGI_OUTDUPL_FRAME_INFO info;
        ComPtr<IDXGIResource> frame;
        ComPtr<ID3D11Texture2D> picture;
        HRESULT hr = copies->AcquireNextFrame(2, &info, &frame);
        if (hr == DXGI_ERROR_WAIT_TIMEOUT) return 0;
        check(hr, "the next frame");
        check(frame.As(&picture), "the picture of a frame");
        const UINT dotRow = box.bottom - box.top;
        if (counts && info.LastPresentTime.QuadPart) {
            const double received = now();
            DWM_TIMING_INFO own{};
            own.cbSize = sizeof own;
            latest = {seconds(info.LastPresentTime), info.AccumulatedFrames, 0, SUCCEEDED(DwmGetCompositionTimingInfo(nullptr, &own)), own.cFrame, own.cRefresh};
            LARGE_INTEGER period;
            period.QuadPart = LONGLONG(own.qpcRefreshPeriod);
            latest.period = seconds(period);
            latest.received = received;
            const D3D11_BOX first{0, 0, 0, 1, 1, 1};
            context->CopySubresourceRegion(part.Get(), 0, 0, dotRow, 0, picture.Get(), 0, &first);
        }
        context->CopySubresourceRegion(part.Get(), 0, 0, 0, 0, picture.Get(), 0, &box);
        D3D11_MAPPED_SUBRESOURCE bits;
        check(context->Map(part.Get(), 0, D3D11_MAP_READ, 0, &bits), "reading the copy");
        if (latest.at > 0) {
            const BYTE *dot = static_cast<const BYTE *>(bits.pData) + size_t(dotRow) * bits.RowPitch;
            std::memcpy(&latest.dot, dot, sizeof latest.dot);
            latest.dot &= 0xFFFFFF;
        }
        fresh.clear();
        for (const RECT &r : parts)
            for (LONG y = r.top; y < r.bottom; y++) {
                const BYTE *row = static_cast<BYTE *>(bits.pData) + size_t(y - LONG(box.top)) * bits.RowPitch;
                fresh.insert(fresh.end(), row + size_t(r.left - LONG(box.left)) * 4, row + size_t(r.right - LONG(box.left)) * 4);
            }
        context->Unmap(part.Get(), 0);
        check(copies->ReleaseFrame(), "releasing the frame");
        if (latest.at > 0) latest.read = now();
        bool different = fresh != last;
        last.swap(fresh);
        return different ? seconds(info.LastPresentTime) : 0;
    }
};

/// Why nobody can tell how many refreshes there were from the first of these, the last one before the key, to the last one, where
/// something moved; empty if all of them have been seen: one by one, as many as the window manager made, a new dot in each.
std::string doubt(const std::vector<Refresh> &seen, Dot &dot) {
    for (size_t i = 1; i < seen.size(); i++) {
        if (seen[i].together != 1) return "several refreshes in one";
        if (seen[i].dot <= seen[i - 1].dot) return "the dot stood still";
    }
    for (const Refresh &r : seen)
        if (!r.told || r.period <= 0) return "the window manager does not tell";
    if (seen.back().frame - seen.front().frame != seen.size() - 1) return "the window manager made another number of pictures";
    if (dot.pause(seen.front().at, seen.back().at) > seen.back().period / 2) return "the dot was late";
    return "";
}
void countRefreshes(Screen &screen, int count, char **words) {
    Dot dot;
    screen.counts = true;
    std::vector<double> gaps;
    Refresh before; // the last one so far
    auto see = [&] {
        const double change = screen.changed();
        if (screen.latest.at > 0) {
            if (before.at > 0 && screen.latest.together) gaps.push_back(1000 * (screen.latest.at - before.at) / screen.latest.together);
            before = screen.latest;
        }
        return change;
    };
    for (double until = now() + 0.5; now() < until;) see();
    for (int i = 3; i < count; i++) {
        const int scan = int(std::strtol(words[i], nullptr, 0));
        std::vector<Refresh> seen{before};
        double start = now(), shown = 0;
        press(scan, true);
        while (shown <= start && now() < start + 0.3) {
            shown = see();
            if (screen.latest.at <= 0) continue;
            if (screen.latest.at <= start) seen.clear(); // it was there before the key
            seen.push_back(screen.latest);
        }
        press(scan, false);
        std::string why = shown <= start ? "no answer" : seen.front().at <= 0 ? "nothing before the key" : doubt(seen, dot);
        std::printf("%.1f %d %s |", shown > start ? 1000 * (shown - start) : -1., why.empty() ? int(seen.size()) - 1 : 0, why.empty() ? "ok" : why.c_str());
        for (const Refresh &r : seen)
            std::printf(" %.1f:%u:%lu:%llu:%llu:%.2f:%.2f", 1000 * (r.at - start), r.together, r.dot, r.frame - seen.front().frame,
                        r.refresh - seen.front().refresh, 1000 * (r.received - r.at), 1000 * (r.read - r.received));
        std::printf("\n");
        for (double until = now() + 0.55 + 0.007 * (i % 5); now() < until;) see(); // not always at the same moment of a frame
    }
    std::sort(gaps.begin(), gaps.end());
    std::printf("each %.2f\n", gaps.empty() ? -1. : gaps[gaps.size() / 2]);
}
} // namespace

int main(int count, char **words) {
    if (count < 4) return 2;
    SetProcessDPIAware();
    auto number = [&](int i) { return std::strtol(words[i], nullptr, 0); };
    Screen screen(words[1]);
    auto look = [&](double until) { while (now() < until) screen.changed(); };
    look(now() + 0.5);
    if (!std::strcmp(words[2], "answers")) {
        for (int i = 3; i < count; i++) {
            double start = now(), shown = 0;
            press(number(i), true);
            while (shown <= start && now() < start + 0.3) shown = screen.changed();
            press(number(i), false);
            std::printf("%.1f\n", shown > start ? 1000 * (shown - start) : -1.);
            look(now() + 0.55 + 0.007 * (i % 5)); // not always at the same moment of a frame
        }
        return 0;
    }
    if (!std::strcmp(words[2], "refreshes")) return countRefreshes(screen, count, words), 0;
    double rate = std::strtod(words[3], nullptr), length = std::strtod(words[4], nullptr), start = now(), end = start + length, last = 0;
    std::vector<double> changes;
    int sent = 0;
    bool down = false;
    while (now() < end + 1) {
        double beat = (now() - start) * rate;
        int scan = number(5 + sent % (count - 5));
        if (!down && beat >= sent && now() < end) press(scan, down = true), last = 1000 * (now() - start);
        if (down && beat >= sent + std::min(0.45, 0.08 * rate)) press(scan, down = false), sent++;
        if (double shown = screen.changed()) changes.push_back(1000 * (shown - start));
    }
    std::printf("%d\n%.1f\n", sent, last);
    for (double t : changes) std::printf("%.1f\n", t);
}
