// Where the time of a frame goes while the cats type: drawing, handing the picture to Windows, waiting for the screen.
//   cmake --build build/win --config Release --target frames && build/win/Release/frames.exe
#include "../../win/App.h"

#include <dwmapi.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
struct Times {
    std::vector<double> all;
    void print(const char *what) {
        std::sort(all.begin(), all.end());
        std::printf("     %-22s half under %5.2f ms, 95 of 100 under %5.2f ms, worst %5.2f ms\n", what, 1000 * all[all.size() / 2],
                    1000 * all[all.size() * 95 / 100], 1000 * all.back());
    }
};

void run(const char *name, D2D1_RENDER_TARGET_TYPE type, HWND window, HDC memory, int w, int h, float scale) {
    ComPtr<ID2D1DCRenderTarget> target;
    auto kind = D2D1::RenderTargetProperties(type, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
    check(pictures->d2d->CreateDCRenderTarget(&kind, &target), L"Direct2D");
    std::map<int, Shown> open;

    NekoCore *core = nk_create(1);
    pictures->describe(core);
    NkScript *script = nk_script("type 0 15 three cats press the very same keys as you do, one by one");
    Times cats, opening, draw, hand, screen;
    double start = seconds();
    for (int i = 0; i < 200; i++) {
        double t = seconds();
        auto lap = [&](Times &into) { double now = seconds(); into.all.push_back(now - t); t = now; };
        nk_script_play(script, core, t - start);
        nk_tick(core, t);
        lap(cats);
        auto picture = [&](int image) {
            Shown &shown = open[image];
            if (!shown.bitmap) {
                double before = seconds();
                ComPtr<IWICBitmapSource> file = pictures->load(nk_image_path(image));
                file->GetSize(&shown.w, &shown.h);
                check(target->CreateBitmapFromWicBitmap(file.Get(), nullptr, &shown.bitmap), L"Direct2D");
                opening.all.push_back(seconds() - before);
                t += opening.all.back(); // the app does this beforehand, on another thread
            }
            return shown;
        };
        RECT whole{0, 0, w, h};
        check(target->BindDC(memory, &whole), L"Direct2D");
        target->BeginDraw();
        target->Clear(D2D1::ColorF(0, 0));
        drawSprites(target.Get(), core, picture, D2D1::Matrix3x2F::Scale(scale, scale));
        check(target->EndDraw(), L"Direct2D");
        lap(draw);
        POINT at{100, 100}, origin{};
        SIZE size{w, h};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(window, nullptr, &at, &size, memory, &origin, 0, &blend, ULW_ALPHA);
        lap(hand);
        DwmFlush();
        lap(screen);
    }
    auto card = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_HARDWARE);
    std::printf("%s (%s): %.0f frames a second\n", name, target->IsSupported(&card) ? "graphics card" : "processor", 200 / (seconds() - start));
    cats.print("deciding");
    opening.print("opening a picture");
    draw.print("drawing");
    hand.print("handing over");
    screen.print("waiting for the screen");
}
} // namespace

int main() {
    check(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED), L"COM");
    pictures = new Pictures;
    float scale = float(nk_points_per_px());
    NekoCore *all = nk_create(1); // the three cats
    int w = int(std::ceil(nk_scene_width(all) * scale)), h = int(std::ceil(nk_scene_height(all) * scale));
    HWND window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"", WS_POPUP, 0, 0, 0, 0,
                                  nullptr, nullptr, nullptr, nullptr);
    ShowWindow(window, SW_SHOWNOACTIVATE);
    HDC memory = CreateCompatibleDC(nullptr);
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void *bits;
    SelectObject(memory, CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0));
    std::printf("a picture of %d x %d\n", w, h);
    run("as Windows chooses", D2D1_RENDER_TARGET_TYPE_DEFAULT, window, memory, w, h, scale);
    run("on the processor", D2D1_RENDER_TARGET_TYPE_SOFTWARE, window, memory, w, h, scale);
}
