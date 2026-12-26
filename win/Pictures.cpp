#include "App.h"

#include <algorithm>
#include <cmath>

Pictures *pictures;

Pictures::Pictures() {
    check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)), L"WIC");
    check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d.GetAddressOf()), L"Direct2D");
    check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown **>(write.GetAddressOf())),
          L"DirectWrite");
}

/// One line of text. `room`: how wide it may get.
ComPtr<IDWriteTextLayout> Pictures::line(const std::wstring &words, float size, DWRITE_FONT_WEIGHT weight, float room) {
    static constexpr const wchar_t *locale[] = {L"ko-KR", L"en-US", L"ja-JP"};
    ComPtr<IDWriteTextFormat> format;
    ComPtr<IDWriteTextLayout> layout;
    check(write->CreateTextFormat(L"Segoe UI", nullptr, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size,
                                  locale[launch.language], &format), L"DirectWrite");
    check(write->CreateTextLayout(words.c_str(), UINT32(words.size()), format.Get(), room, 400, &layout), L"DirectWrite");
    return layout;
}

ComPtr<IWICBitmapSource> Pictures::load(const std::string &path) {
    Resource file = resource(path);
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapSource> picture;
    check(wic->CreateStream(&stream), L"WIC");
    check(stream->InitializeFromMemory(const_cast<BYTE *>(file.data), file.size), L"WIC");
    check(wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder), wide(path).c_str());
    check(decoder->GetFrame(0, &frame), L"WIC");
    check(WICConvertBitmapSource(GUID_WICPixelFormat32bppPBGRA, frame.Get(), &picture), L"WIC");
    return picture;
}

void Pictures::describe(NekoCore *core) {
    for (int i = 0; i < nk_shape_count(); i++) {
        ComPtr<IWICBitmapSource> picture = load(nk_image_path(i));
        UINT w, h;
        picture->GetSize(&w, &h);
        std::vector<uint8_t> pixels(size_t(w) * h * 4), alpha(size_t(w) * h);
        check(picture->CopyPixels(nullptr, w * 4, UINT(pixels.size()), pixels.data()), L"WIC");
        for (size_t p = 0; p < alpha.size(); p++) alpha[p] = pixels[p * 4 + 3];
        nk_set_image(core, i, int(w), int(h), alpha.data(), int(w));
    }
}

// ── The window ──

Painter::~Painter() {
    if (reader.joinable()) {
        {
            std::lock_guard<std::mutex> mine(turn);
            over = true;
        }
        more.notify_one();
        reader.join();
    }
    if (memory) DeleteDC(memory);
    if (canvas) DeleteObject(canvas);
}

void Painter::resize(int w, int h, double s) {
    scale = s;
    if (w == width && h == height) return;
    width = w;
    height = h;
    if (!memory) memory = CreateCompatibleDC(nullptr);
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void *bits;
    HBITMAP fresh = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    SelectObject(memory, fresh);
    if (canvas) DeleteObject(canvas);
    canvas = fresh;
}

void Painter::connect() {
    if (!target) {
        made = 0;
        auto kind = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                                                 D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
        check(pictures->d2d->CreateDCRenderTarget(&kind, &target), L"Direct2D");
    }
    if (made == scale) return;
    made = scale;
    open.clear();
    coming.clear();
    bytes = 0;
}

Painter::Read Painter::read(Pictures &from, int image, double scale) {
    ComPtr<IWICBitmapSource> picture = from.load(nk_image_path(image));
    ComPtr<IWICBitmapScaler> shrunk;
    Read r;
    r.image = image;
    r.scale = scale;
    picture->GetSize(&r.w, &r.h);
    r.across = std::max(1u, UINT(std::lround(r.w * scale)));
    r.down = std::max(1u, UINT(std::lround(r.h * scale)));
    r.pixels.resize(size_t(r.across) * r.down * 4);
    check(from.wic->CreateBitmapScaler(&shrunk), L"WIC");
    check(shrunk->Initialize(picture.Get(), r.across, r.down, WICBitmapInterpolationModeFant), L"WIC");
    check(shrunk->CopyPixels(nullptr, r.across * 4, UINT(r.pixels.size()), r.pixels.data()), L"WIC");
    return r;
}

void Painter::keep(const Read &r) {
    Open fresh{{nullptr, r.w, r.h}, r.pixels.size(), uses};
    check(target->CreateBitmap({r.across, r.down}, r.pixels.data(), r.across * 4,
                               D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96),
                               &fresh.shown.bitmap), L"Direct2D");
    open[r.image] = fresh;
    bytes += fresh.bytes;
    while (bytes > kRoom) {
        auto oldest = std::min_element(open.begin(), open.end(), [](auto &a, auto &b) { return a.second.used < b.second.used; });
        if (oldest->first == r.image) break;
        bytes -= oldest->second.bytes;
        open.erase(oldest);
    }
}

void Painter::takeIn() {
    std::vector<Read> fresh;
    {
        std::lock_guard<std::mutex> mine(turn);
        fresh.swap(ready);
    }
    for (const Read &r : fresh) {
        if (r.scale != scale) continue;
        coming.erase(r.image);
        if (!open.count(r.image)) keep(r);
    }
}

void Painter::prepare(NekoCore *core) {
    const int *list;
    int n = nk_soon(core, &list);
    std::lock_guard<std::mutex> mine(turn);
    const size_t each = open.empty() ? 0 : bytes / open.size(); // on the average
    for (int i = 0; i < n && size_t(i) * each < kRoom / 4 * 3; i++) { // no more than there is room for
        uses++;
        auto there = open.find(list[i]);
        if (there != open.end()) there->second.used = uses;
        else if (coming.insert(list[i]).second) wanted.push_back({list[i], scale});
    }
    if (!wanted.empty()) more.notify_one();
    if (reader.joinable()) return;
    reader = std::thread([this] {
        check(CoInitializeEx(nullptr, COINIT_MULTITHREADED), L"COM");
        Pictures own;
        std::unique_lock<std::mutex> mine(turn);
        for (;;) {
            more.wait(mine, [this] { return over || !wanted.empty(); });
            if (over) return;
            auto [image, size] = wanted.front();
            wanted.pop_front();
            mine.unlock();
            Read r = read(own, image, size);
            mine.lock();
            ready.push_back(std::move(r));
        }
    });
}

Shown Painter::picture(int image) {
    uses++;
    if (!open.count(image)) keep(read(*pictures, image, scale));
    Open &it = open[image];
    it.used = uses;
    return it.shown;
}

static void drawText(ID2D1RenderTarget *target, const NkSprite &s) {
    ComPtr<ID2D1SolidColorBrush> paint;
    check(target->CreateSolidColorBrush(D2D1::ColorF(s.color, s.alpha), &paint), L"Direct2D");
    ComPtr<IDWriteTextLayout> line = pictures->line(wide(s.text), s.size, DWRITE_FONT_WEIGHT_EXTRA_BOLD, 0);
    line->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    line->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER); // around the middle, as there is no room
    DWRITE_LINE_METRICS height;
    UINT32 lines;
    check(line->GetLineMetrics(&height, 1, &lines), L"DirectWrite");
    constexpr float capitals = 0.7f; // of the size, in Segoe UI
    target->DrawTextLayout({0, s.size * capitals / 2 - height.baseline}, line.Get(), paint.Get());
}

void drawSprites(ID2D1RenderTarget *target, NekoCore *core, const std::function<Shown(int)> &picture, const D2D1_MATRIX_3X2_F &place) {
    const NkSprite *list;
    for (int i = 0, n = nk_sprites(core, &list); i < n; i++) {
        const NkSprite &s = list[i];
        if (s.image == NK_TEXT) {
            target->SetTransform(D2D1::Matrix3x2F(s.a, s.b, s.c, s.d, s.tx, s.ty) * *D2D1::Matrix3x2F::ReinterpretBaseType(&place));
            drawText(target, s);
            continue;
        }
        Shown shown = picture(s.image);
        target->SetTransform(D2D1::Matrix3x2F(s.a, s.b, s.c, s.d, s.tx, s.ty) *
                             *D2D1::Matrix3x2F::ReinterpretBaseType(&place));
        target->DrawBitmap(shown.bitmap.Get(), D2D1::RectF(0, 0, float(shown.w), float(shown.h)), s.alpha, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }
    target->SetTransform(D2D1::Matrix3x2F::Identity());
}

void Painter::draw(NekoCore *core, HWND window, POINT at) {
    connect();
    takeIn();
    RECT whole{0, 0, width, height};
    check(target->BindDC(memory, &whole), L"Direct2D");
    target->BeginDraw();
    target->Clear(D2D1::ColorF(0, 0));
    drawSprites(target.Get(), core, [this](int image) { return picture(image); }, D2D1::Matrix3x2F::Scale(float(scale), float(scale)));
    HRESULT hr = target->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) { // the graphics card went away; the next frame starts over
        target.Reset();
        return;
    }
    check(hr, L"Direct2D");
    SIZE size{width, height};
    POINT origin{};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(window, nullptr, &at, &size, memory, &origin, 0, &blend, ULW_ALPHA);
    prepare(core);
}

// ── Today's card ──

ComPtr<IWICBitmap> Pictures::card(int64_t count) {
    constexpr float side = 1080;
    ComPtr<IWICBitmap> page;
    ComPtr<ID2D1RenderTarget> ctx;
    ComPtr<ID2D1SolidColorBrush> ink, soft, white;
    check(wic->CreateBitmap(UINT(side), UINT(side), GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &page), L"WIC");
    check(d2d->CreateWicBitmapRenderTarget(page.Get(), D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
              D2D1::PixelFormat(DXGI_FORMAT_UNKNOWN, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96), &ctx), L"Direct2D");
    ctx->CreateSolidColorBrush(D2D1::ColorF(0.16f, 0.13f, 0.24f), &ink);
    ctx->CreateSolidColorBrush(D2D1::ColorF(0.16f, 0.13f, 0.24f, 0.75f), &soft);
    ctx->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White), &white);
    auto line = [&](const std::wstring &words, float size, DWRITE_FONT_WEIGHT weight) { return this->line(words, size, weight, side); };

    ctx->BeginDraw();
    ctx->Clear(D2D1::ColorF(0.847f, 0.816f, 0.945f));
    auto title = line(text(NK_T_CARD_TITLE), 52, DWRITE_FONT_WEIGHT_BOLD);
    title->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    ctx->DrawTextLayout({0, 62}, title.Get(), soft.Get());
    std::wstring number = std::to_wstring(count);
    for (int i = int(number.size()) - 3; i > 0; i -= 3) number.insert(size_t(i), L",");
    UINT32 digits = UINT32(number.size());
    number += text(NK_T_CARD_UNIT);
    auto big = line(number, 170, DWRITE_FONT_WEIGHT_EXTRA_BOLD);
    big->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    big->SetFontSize(64, {digits, UINT32(number.size()) - digits});
    ctx->DrawTextLayout({0, 112}, big.Get(), ink.Get());

    // The strip at the bottom: who they are, and the way to the phone app.
    D2D1_RECT_F qr{850, 850, 1040, 1040};
    ctx->FillRoundedRectangle({{qr.left - 10, qr.top - 10, qr.right + 10, qr.bottom + 10}, 22, 22}, white.Get());
    ComPtr<ID2D1Bitmap> code;
    check(ctx->CreateBitmapFromWicBitmap(load("qr-app.png").Get(), nullptr, &code), L"Direct2D");
    ctx->DrawBitmap(code.Get(), qr, 1, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    ctx->DrawTextLayout({48, 900}, line(text(NK_T_CARD_QR), 40, DWRITE_FONT_WEIGHT_BOLD).Get(), ink.Get());
    ctx->DrawTextLayout({48, 962}, line(text(NK_T_CARD_FOOT), 30, DWRITE_FONT_WEIGHT_MEDIUM).Get(), soft.Get());

    NekoCore *core = nk_create(1);
    describe(core);
    nk_pose_for_card(core);
    auto picture = [&](int image) {
        ComPtr<IWICBitmapSource> file = load(nk_image_path(image));
        Shown shown;
        file->GetSize(&shown.w, &shown.h);
        check(ctx->CreateBitmapFromWicBitmap(file.Get(), nullptr, &shown.bitmap), L"Direct2D");
        return shown;
    };
    NkRect content = nk_content(core);
    float k = float(std::min(980 / content.w, 470 / content.h)); // between the number and the strip
    drawSprites(ctx.Get(), core, picture, D2D1::Matrix3x2F::Scale(k, k) *
                D2D1::Matrix3x2F::Translation(side / 2 - float(content.x + content.w / 2) * k, 810 - float(content.y + content.h) * k));
    nk_destroy(core);
    check(ctx->EndDraw(), L"Direct2D");
    return page;
}

std::vector<uint8_t> Pictures::png(IWICBitmap *picture) {
    ComPtr<IStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    check(CreateStreamOnHGlobal(nullptr, TRUE, &stream), L"PNG");
    check(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder), L"PNG");
    check(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), L"PNG");
    check(encoder->CreateNewFrame(&frame, nullptr), L"PNG");
    check(frame->Initialize(nullptr), L"PNG");
    check(frame->WriteSource(picture, nullptr), L"PNG");
    check(frame->Commit(), L"PNG");
    check(encoder->Commit(), L"PNG");
    STATSTG about;
    check(stream->Stat(&about, STATFLAG_NONAME), L"PNG");
    std::vector<uint8_t> bytes(size_t(about.cbSize.QuadPart));
    check(stream->Seek({}, STREAM_SEEK_SET, nullptr), L"PNG");
    check(stream->Read(bytes.data(), ULONG(bytes.size()), nullptr), L"PNG");
    return bytes;
}

HBITMAP Pictures::forWindow(IWICBitmapSource *picture, int side) {
    ComPtr<IWICBitmapScaler> shrunk;
    UINT w, h;
    picture->GetSize(&w, &h);
    check(wic->CreateBitmapScaler(&shrunk), L"WIC");
    check(shrunk->Initialize(picture, UINT(side), UINT(side), UINT(side) >= w ? WICBitmapInterpolationModeNearestNeighbor
                                                                            : WICBitmapInterpolationModeFant), L"WIC");
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), side, -side, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void *bits;
    HBITMAP bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    check(shrunk->CopyPixels(nullptr, UINT(side) * 4, UINT(side * side) * 4, static_cast<BYTE *>(bits)), L"WIC");
    return bitmap;
}
