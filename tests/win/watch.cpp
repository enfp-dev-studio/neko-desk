// Watches parts of the screen frame by frame through desktop duplication, which tells when Windows showed each one.
// The parts are given as <left>,<top>,<width>,<height> with a ; between them.
//   watch.exe <parts> answers <scan code>...
//     presses the keys one by one, and prints the milliseconds to the first change after each; -1 for none
//   watch.exe <parts> typing <presses a second> <seconds> <scan code>...
//     prints how many keys were pressed, when the last one was, and then when the parts changed until a second after that
#define NOMINMAX
#include <windows.h>

#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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

struct Screen {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGIOutputDuplication> copies;
    ComPtr<ID3D11Texture2D> part;
    std::vector<RECT> parts;
    D3D11_BOX box{UINT_MAX, UINT_MAX, 0, 0, 0, 1}; // around all of them
    std::vector<BYTE> last, fresh;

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
        about.Height = box.bottom - box.top;
        about.MipLevels = about.ArraySize = about.SampleDesc.Count = 1;
        about.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        about.Usage = D3D11_USAGE_STAGING;
        about.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        check(device->CreateTexture2D(&about, nullptr, &part), "a place for the copy");
    }
    /// Waits a little for the next frame. When a part looks different in it, tells when it was shown; otherwise 0.
    double changed() {
        DXGI_OUTDUPL_FRAME_INFO info;
        ComPtr<IDXGIResource> frame;
        ComPtr<ID3D11Texture2D> picture;
        HRESULT hr = copies->AcquireNextFrame(2, &info, &frame);
        if (hr == DXGI_ERROR_WAIT_TIMEOUT) return 0;
        check(hr, "the next frame");
        check(frame.As(&picture), "the picture of a frame");
        context->CopySubresourceRegion(part.Get(), 0, 0, 0, 0, picture.Get(), 0, &box);
        D3D11_MAPPED_SUBRESOURCE bits;
        check(context->Map(part.Get(), 0, D3D11_MAP_READ, 0, &bits), "reading the copy");
        fresh.clear();
        for (const RECT &r : parts)
            for (LONG y = r.top; y < r.bottom; y++) {
                const BYTE *row = static_cast<BYTE *>(bits.pData) + size_t(y - LONG(box.top)) * bits.RowPitch;
                fresh.insert(fresh.end(), row + size_t(r.left - LONG(box.left)) * 4, row + size_t(r.right - LONG(box.left)) * 4);
            }
        context->Unmap(part.Get(), 0);
        copies->ReleaseFrame();
        bool different = fresh != last;
        last.swap(fresh);
        return different ? seconds(info.LastPresentTime) : 0;
    }
};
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
