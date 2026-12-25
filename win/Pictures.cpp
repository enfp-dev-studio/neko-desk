#include "App.h"

#include <algorithm>
#include <cmath>

Pictures *pictures;

Pictures::Pictures() {
    check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)), L"WIC");
    check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d.GetAddressOf()), L"Direct2D");
    check(d2d->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                             D2D1_LINE_JOIN_ROUND), nullptr, 0, &round), L"Direct2D");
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
    for (int i = 0; i < nk_image_count(); i++) {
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

/// Makes the target, and every picture once at the size it has on screen.
void Painter::connect() {
    if (!target) {
        made = 0;
        auto kind = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                                                 D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
        check(pictures->d2d->CreateDCRenderTarget(&kind, &target), L"Direct2D");
    }
    if (made == scale) return;
    made = scale;
    scaled.clear();
    for (int i = 0; i < nk_image_count(); i++) {
        ComPtr<IWICBitmapSource> picture = pictures->load(nk_image_path(i));
        ComPtr<IWICBitmapScaler> shrunk;
        ComPtr<ID2D1Bitmap> bitmap;
        UINT w, h;
        picture->GetSize(&w, &h);
        check(pictures->wic->CreateBitmapScaler(&shrunk), L"WIC");
        check(shrunk->Initialize(picture.Get(), std::max(1u, UINT(std::lround(w * scale))), std::max(1u, UINT(std::lround(h * scale))),
                                WICBitmapInterpolationModeFant), L"WIC");
        check(target->CreateBitmapFromWicBitmap(shrunk.Get(), nullptr, &bitmap), L"Direct2D");
        scaled.push_back(bitmap);
    }
}

static void drawText(ID2D1RenderTarget *target, const NkSprite &s) {
    ComPtr<ID2D1SolidColorBrush> paint;
    check(target->CreateSolidColorBrush(D2D1::ColorF(s.color, s.alpha), &paint), L"Direct2D");
    ComPtr<IDWriteTextLayout> line = pictures->line(wide(s.text), s.width, DWRITE_FONT_WEIGHT_EXTRA_BOLD, 0);
    line->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    line->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER); // around the middle, as there is no room
    DWRITE_LINE_METRICS height;
    UINT32 lines;
    check(line->GetLineMetrics(&height, 1, &lines), L"DirectWrite");
    constexpr float capitals = 0.7f; // of the size, in Segoe UI
    target->DrawTextLayout({0, s.width * capitals / 2 - height.baseline}, line.Get(), paint.Get());
}

static void drawCurve(ID2D1RenderTarget *target, const NkSprite &s) {
    static_assert(sizeof(NkPoint) == sizeof(D2D1_POINT_2F), "points go straight to Direct2D");
    ComPtr<ID2D1PathGeometry> shape;
    ComPtr<ID2D1GeometrySink> sink;
    ComPtr<ID2D1SolidColorBrush> paint;
    check(pictures->d2d->CreatePathGeometry(&shape), L"Direct2D");
    check(shape->Open(&sink), L"Direct2D");
    auto *points = reinterpret_cast<const D2D1_POINT_2F *>(s.points);
    bool fill = s.image == NK_FILL; // even-odd is what a sink starts with
    for (int part = 0, from = 0; part < s.paths; from = s.ends[part++]) {
        sink->BeginFigure(points[from], fill ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddLines(points + from + 1, UINT32(s.ends[part] - from - 1));
        sink->EndFigure(fill ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
    }
    check(sink->Close(), L"Direct2D");
    check(target->CreateSolidColorBrush(D2D1::ColorF(s.color, s.alpha), &paint), L"Direct2D");
    if (fill) target->FillGeometry(shape.Get(), paint.Get());
    else target->DrawGeometry(shape.Get(), paint.Get(), s.width, pictures->round.Get());
}

void drawSprites(ID2D1RenderTarget *target, NekoCore *core, const std::vector<ComPtr<ID2D1Bitmap>> &bitmaps, float k,
                 const D2D1_MATRIX_3X2_F &place) {
    const NkSprite *list;
    for (int i = 0, n = nk_sprites(core, &list); i < n; i++) {
        const NkSprite &s = list[i];
        if (s.image == NK_TEXT) {
            target->SetTransform(D2D1::Matrix3x2F(s.a, s.b, s.c, s.d, s.tx, s.ty) * *D2D1::Matrix3x2F::ReinterpretBaseType(&place));
            drawText(target, s);
            continue;
        }
        if (s.image < 0) {
            target->SetTransform(place);
            drawCurve(target, s);
            continue;
        }
        ID2D1Bitmap *bitmap = bitmaps[size_t(s.image)].Get();
        D2D1_SIZE_F size = bitmap->GetSize();
        target->SetTransform(D2D1::Matrix3x2F(s.a, s.b, s.c, s.d, s.tx, s.ty) *
                             *D2D1::Matrix3x2F::ReinterpretBaseType(&place));
        target->DrawBitmap(bitmap, D2D1::RectF(0, 0, size.width / k, s.rows), s.alpha, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
                           D2D1::RectF(0, 0, size.width, s.rows * k));
    }
    target->SetTransform(D2D1::Matrix3x2F::Identity());
}

void Painter::draw(NekoCore *core, HWND window, POINT at) {
    connect();
    RECT whole{0, 0, width, height};
    check(target->BindDC(memory, &whole), L"Direct2D");
    target->BeginDraw();
    target->Clear(D2D1::ColorF(0, 0));
    drawSprites(target.Get(), core, scaled, float(scale), D2D1::Matrix3x2F::Scale(float(scale), float(scale)));
    HRESULT hr = target->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) { // the graphics card went away; the next frame starts over
        target.Reset();
        scaled.clear();
        return;
    }
    check(hr, L"Direct2D");
    SIZE size{width, height};
    POINT origin{};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(window, nullptr, &at, &size, memory, &origin, 0, &blend, ULW_ALPHA);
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
    std::vector<ComPtr<ID2D1Bitmap>> bitmaps{size_t(nk_image_count())};
    const NkSprite *list;
    for (int i = 0, n = nk_sprites(core, &list); i < n; i++) {
        int image = list[i].image;
        if (image >= 0) check(ctx->CreateBitmapFromWicBitmap(load(nk_image_path(image)).Get(), nullptr, &bitmaps[size_t(image)]), L"Direct2D");
    }
    NkRect content = nk_content(core);
    float k = float(980 / content.w);
    drawSprites(ctx.Get(), core, bitmaps, 1, D2D1::Matrix3x2F::Scale(k, k) *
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
