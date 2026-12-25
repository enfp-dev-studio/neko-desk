#include "App.h"

#include <shellapi.h>
#include <shobjidl.h>

#include <algorithm>

namespace {
struct Button { std::wstring name; std::function<void()> press; };

// A small window with things below each other. It is filled again when its screen has another scale.
class Panel {
public:
    std::wstring title;
    std::function<void(Panel &)> fill;
    std::function<void()> closed;
    const RECT *above = nullptr; // placed over this, or in the middle of the screen
    int inner = 420;             // width of the contents
    HWND window = nullptr;

    void open() {
        if (window) {
            SetForegroundWindow(window);
            return;
        }
        static const ATOM type = [] {
            WNDCLASSW c{};
            c.lpfnWndProc = proc;
            c.hInstance = GetModuleHandleW(nullptr);
            c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            c.hIcon = LoadIconW(c.hInstance, MAKEINTRESOURCEW(1));
            c.hbrBackground = HBRUSH(COLOR_WINDOW + 1);
            c.lpszClassName = L"NekoDeskPanel";
            return RegisterClassW(&c);
        }();
        POINT at = above ? POINT{(above->left + above->right) / 2, above->top} : POINT{};
        if (!above) GetCursorPos(&at);
        window = CreateWindowExW(0, MAKEINTATOM(type), title.c_str(), WS_POPUP | WS_CAPTION | WS_SYSMENU, at.x, at.y, 10, 10, nullptr, nullptr,
                                 GetModuleHandleW(nullptr), this);
        refill();
        RECT r;
        GetWindowRect(window, &r);
        MONITORINFO info{};
        info.cbSize = sizeof info;
        GetMonitorInfoW(MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST), &info);
        RECT work = info.rcWork;
        LONG w = r.right - r.left, h = r.bottom - r.top;
        LONG left = above ? at.x - w / 2 : (work.left + work.right - w) / 2, top = above ? at.y - h - 12 : (work.top + work.bottom - h) / 2;
        left = std::max(work.left, std::min(left, work.right - w));
        top = std::max(work.top, std::min(top, work.bottom - h));
        SetWindowPos(window, HWND_TOPMOST, left, top, 0, 0, SWP_NOSIZE | SWP_SHOWWINDOW); // the cats must not sit on our own buttons
        SetForegroundWindow(window);
        SetFocus(GetDlgItem(window, mainButton()));
    }

    int px(int v) const { return MulDiv(v, int(GetDpiForWindow(window)), 96); }

    void label(const std::wstring &words, int size = 14, bool bold = false, bool middle = false) {
        HFONT font = makeFont(size, bold);
        RECT r{0, 0, px(inner), 0};
        HDC dc = GetDC(window);
        HGDIOBJ old = SelectObject(dc, font);
        DrawTextW(dc, words.c_str(), -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(dc, old);
        ReleaseDC(window, dc);
        HWND item = add(L"STATIC", words, SS_NOPREFIX | (middle ? SS_CENTER : SS_LEFT), px(24), y, px(inner), r.bottom);
        SendMessageW(item, WM_SETFONT, WPARAM(font), 0);
        y += r.bottom + px(10);
    }
    void picture(HBITMAP bitmap, int side) {
        bitmaps.push_back(bitmap);
        HWND item = add(L"STATIC", L"", SS_BITMAP | SS_REALSIZECONTROL, px(24) + (px(inner) - side) / 2, y, side, side);
        SendMessageW(item, STM_SETIMAGE, IMAGE_BITMAP, LPARAM(bitmap));
        y += side + px(12);
    }
    void notice(std::wstring words) {
        for (size_t i = 0; (i = words.find(L'\n', i)) != std::wstring::npos; i += 2) words.replace(i, 1, L"\r\n");
        HWND item = add(L"EDIT", words, WS_BORDER | WS_VSCROLL | WS_TABSTOP | ES_MULTILINE | ES_READONLY, px(24), y, px(inner), px(130));
        SendMessageW(item, WM_SETFONT, WPARAM(makeFont(12, false)), 0);
        y += px(130) + px(12);
    }
    void row(std::vector<Button> list) { // the last one is the main one
        HFONT font = makeFont(14, false);
        int x = px(24) + px(inner);
        for (size_t i = list.size(); i-- > 0;) {
            SIZE s;
            HDC dc = GetDC(window);
            HGDIOBJ old = SelectObject(dc, font);
            GetTextExtentPoint32W(dc, list[i].name.c_str(), int(list[i].name.size()), &s);
            SelectObject(dc, old);
            ReleaseDC(window, dc);
            int w = std::max(px(88), int(s.cx) + px(28));
            x -= w;
            HWND item = add(L"BUTTON", list[i].name, WS_TABSTOP | (i + 1 == list.size() ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON), x, y, w, px(30),
                            100 + int(i));
            SendMessageW(item, WM_SETFONT, WPARAM(font), 0);
            x -= px(8);
        }
        buttons = std::move(list);
        y += px(30) + px(12);
    }

private:
    int y = 0;
    std::vector<Button> buttons;
    std::vector<HFONT> fonts;
    std::vector<HBITMAP> bitmaps;

    int mainButton() const { return 100 + int(buttons.size()) - 1; }
    HWND add(const wchar_t *type, const std::wstring &words, DWORD style, int x, int top, int w, int h, int id = 0) {
        return CreateWindowExW(0, type, words.c_str(), WS_CHILD | WS_VISIBLE | style, x, top, w, h, window, HMENU(INT_PTR(id)),
                               GetModuleHandleW(nullptr), nullptr);
    }
    HFONT makeFont(int size, bool bold) { // the font Windows uses for messages in the person's language
        NONCLIENTMETRICSW metrics{};
        metrics.cbSize = sizeof metrics;
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0);
        metrics.lfMessageFont.lfHeight = -px(size);
        metrics.lfMessageFont.lfWeight = bold ? FW_BOLD : FW_NORMAL;
        fonts.push_back(CreateFontIndirectW(&metrics.lfMessageFont));
        return fonts.back();
    }
    void empty() {
        while (HWND child = GetWindow(window, GW_CHILD)) DestroyWindow(child);
        for (HFONT f : fonts) DeleteObject(f);
        for (HBITMAP b : bitmaps) DeleteObject(b);
        fonts.clear();
        bitmaps.clear();
    }
    void refill() {
        empty();
        y = px(20);
        fill(*this);
        RECT r{0, 0, px(inner + 48), y + px(8)};
        AdjustWindowRectExForDpi(&r, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE, 0, GetDpiForWindow(window));
        SetWindowPos(window, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM w, LPARAM l) {
        if (message == WM_NCCREATE) SetWindowLongPtrW(window, GWLP_USERDATA, LONG_PTR(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams));
        auto *panel = reinterpret_cast<Panel *>(GetWindowLongPtrW(window, GWLP_USERDATA));
        switch (message) {
        case WM_COMMAND:
            if (LOWORD(w) == IDCANCEL) DestroyWindow(window);
            else if (size_t i = size_t(LOWORD(w)) - 100; i < panel->buttons.size()) {
                auto press = panel->buttons[i].press; // the button may close the window
                press();
            }
            return 0;
        case DM_GETDEFID: return MAKELRESULT(panel->mainButton(), DC_HASDEFID);
        case WM_CTLCOLORSTATIC: return LRESULT(GetSysColorBrush(COLOR_WINDOW));
        case WM_DPICHANGED: {
            auto *r = reinterpret_cast<RECT *>(l);
            SetWindowPos(window, nullptr, r->left, r->top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            if (panel->window) panel->refill();
            return 0;
        }
        case WM_DESTROY:
            panel->empty();
            panel->window = nullptr;
            if (panel->closed) panel->closed();
            return 0;
        }
        return DefWindowProcW(window, message, w, l);
    }
};

Panel greeting, today, phone, about;
ComPtr<IWICBitmap> card;
int cardDay;

std::wstring plainTitle(int id) {
    std::wstring s = text(id);
    s.erase(std::remove(s.begin(), s.end(), L'…'), s.end());
    return s;
}

void copyCard() {
    constexpr int side = 1080;
    std::vector<uint8_t> png = pictures->png(card.Get());
    auto global = [](const void *head, size_t headSize, const uint8_t *body, size_t size) {
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, headSize + size);
        auto *to = static_cast<uint8_t *>(GlobalLock(memory));
        memcpy(to, head, headSize);
        memcpy(to + headSize, body, size);
        GlobalUnlock(memory);
        return memory;
    };
    std::vector<uint8_t> pixels(size_t(side) * side * 4), upsideDown(pixels.size());
    card->CopyPixels(nullptr, side * 4, UINT(pixels.size()), pixels.data());
    for (int row = 0; row < side; row++) memcpy(&upsideDown[size_t(row) * side * 4], &pixels[size_t(side - 1 - row) * side * 4], side * 4);
    BITMAPINFOHEADER head{sizeof head, side, side, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    if (!OpenClipboard(today.window)) return;
    EmptyClipboard();
    SetClipboardData(RegisterClipboardFormatW(L"PNG"), global("", 0, png.data(), png.size()));
    SetClipboardData(CF_DIB, global(&head, sizeof head, upsideDown.data(), upsideDown.size()));
    CloseClipboard();
    SetDlgItemTextW(today.window, 100, text(NK_T_COPIED).c_str());
}

void saveCard() {
    ComPtr<IFileSaveDialog> dialog;
    ComPtr<IShellItem> item;
    PWSTR path;
    COMDLG_FILTERSPEC type{L"PNG", L"*.png"};
    check(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)), L"Save");
    dialog->SetFileTypes(1, &type);
    dialog->SetDefaultExtension(L"png");
    dialog->SetFileName((L"neko-desk-" + std::to_wstring(cardDay) + L".png").c_str());
    if (FAILED(dialog->Show(today.window)) || FAILED(dialog->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) return;
    std::vector<uint8_t> png = pictures->png(card.Get());
    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD written = 0;
    bool ok = file != INVALID_HANDLE_VALUE && WriteFile(file, png.data(), DWORD(png.size()), &written, nullptr);
    DWORD error = GetLastError();
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    CoTaskMemFree(path);
    if (ok) return;
    wchar_t why[512] = L"";
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, error, 0, why, 512, nullptr);
    MessageBoxW(today.window, why, L"Neko Desk", MB_ICONWARNING);
}
} // namespace

void openLink(const char *url) { ShellExecuteW(nullptr, L"open", wide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL); }

void showGreeting(Cats &cats) {
    static RECT over;
    over = cats.content();
    greeting.title = L"Neko Desk";
    greeting.above = &over;
    greeting.inner = 330;
    greeting.fill = [](Panel &p) {
        p.label(text(NK_T_HELLO_TITLE), 18, true);
        p.label(text(NK_T_HELLO_BODY));
        p.label(text(NK_T_ABOUT_PRIVACY));
        p.row({{text(NK_T_HELLO_OK), [] { DestroyWindow(greeting.window); }}});
    };
    greeting.closed = [] { settings::set(L"greeted", 1); };
    greeting.open();
}

void showToday(Cats &cats) {
    cats.save();
    card = pictures->card(cats.today(&cardDay));
    if (today.window) DestroyWindow(today.window);
    today.title = plainTitle(NK_T_TODAY);
    today.inner = 400;
    today.fill = [](Panel &p) {
        p.picture(pictures->forWindow(card.Get(), p.px(400)), p.px(400));
        p.row({{text(NK_T_COPY), copyCard}, {text(NK_T_SAVE), saveCard}});
    };
    today.open();
}

void showPhone() {
    phone.title = plainTitle(NK_T_PHONE);
    phone.inner = 360;
    phone.fill = [](Panel &p) {
        p.label(text(NK_T_PHONE_TITLE), 18, true, true);
        p.picture(pictures->forWindow(pictures->load("qr-app.png").Get(), p.px(200)), p.px(200));
        p.label(text(NK_T_PHONE_BODY), 14, false, true);
        p.row({{text(NK_T_PHONE_OPEN), [] { openLink(NK_URL_PHONE_APP); }}});
    };
    phone.open();
}

void showAbout() {
    about.title = plainTitle(NK_T_ABOUT);
    about.inner = 440;
    about.fill = [](Panel &p) {
        p.picture(pictures->forWindow(pictures->load("icon/app-1024.png").Get(), p.px(88)), p.px(88));
        p.label(L"Neko Desk", 22, true, true);
        p.label(text(NK_T_VERSION) + L" " + NK_VERSION + L" · © 2026 enfpdev", 14, false, true);
        p.label(text(NK_T_ABOUT_TAGLINE));
        p.label(text(NK_T_ABOUT_PRIVACY));
        p.label(text(NK_T_ABOUT_ART));
        p.label(text(NK_T_ABOUT_SOURCE));
        Resource license = resource("LICENSE");
        p.notice(wide(std::string(reinterpret_cast<const char *>(license.data), license.size)));
        p.row({{text(NK_T_CLOSE), [] { DestroyWindow(about.window); }}});
    };
    about.open();
}

bool panelMessage(MSG &message) {
    for (Panel *p : {&greeting, &today, &phone, &about})
        if (p->window && IsDialogMessageW(p->window, &message)) return true;
    return false;
}
