#include "App.h"

#include <shellapi.h>

#include <algorithm>
#include <cstdio>

Options launch;

std::wstring wide(const std::string &s) {
    std::wstring out(size_t(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0)), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), int(out.size()));
    return out;
}
std::wstring text(int id) { return wide(nk_text(launch.language, id)); }

void check(HRESULT hr, const wchar_t *what) {
    if (SUCCEEDED(hr)) return;
    wchar_t words[256];
    swprintf(words, 256, L"Neko Desk: %ls (0x%08lX)", what, static_cast<unsigned long>(hr));
    MessageBoxW(nullptr, words, L"Neko Desk", MB_ICONERROR);
    ExitProcess(1);
}

/// "sounds/purr.wav" is stored as SOUNDS_PURR_WAV: resource names cannot hold slashes. See CMakeLists.txt.
Resource resource(const std::string &path) {
    std::wstring name = wide(path);
    for (wchar_t &c : name) c = iswalnum(c) ? wchar_t(towupper(c)) : L'_';
    HRSRC found = FindResourceW(nullptr, name.c_str(), RT_RCDATA);
    if (!found) check(HRESULT_FROM_WIN32(GetLastError()), wide(path).c_str());
    return {static_cast<const uint8_t *>(LockResource(LoadResource(nullptr, found))), SizeofResource(nullptr, found)};
}

double seconds() {
    static const double tick = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1.0 / double(f.QuadPart); }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return double(t.QuadPart) * tick;
}

namespace {
Cats cats;
enum Item { CAT = 1, SIZE_ = 10, LETTERS = 20, CLICK_THROUGH, HIDE_FULLSCREEN, SOUND, OPEN_AT_LOGIN, TODAY, PHONE, UPDATES, ABOUT, QUIT };

void add(HMENU menu, int id, int name, bool on = false, bool enabled = true) {
    AppendMenuW(menu, MF_STRING | (on ? MF_CHECKED : 0u) | (enabled ? 0u : MF_GRAYED), UINT_PTR(id), text(name).c_str());
}
void toggle(const wchar_t *name, int otherwise) {
    settings::set(name, !settings::get(name, otherwise));
    cats.applySettings();
}

void showMenu(POINT at) {
    HMENU menu = CreatePopupMenu(), breeds = CreatePopupMenu(), sizes = CreatePopupMenu();
    int on = settings::cats();
    for (int b = 0; b < NK_BREEDS; b++) add(breeds, CAT + b, NK_T_CHEESE + b, on >> b & 1, on != 1 << b); // at least one cat stays
    for (int s = 0; s < 3; s++) add(sizes, SIZE_ + s, NK_T_SMALL + s, settings::size() == s);
    if (cats.isPrivate) {
        add(menu, 0, NK_T_PRIVATE_NOW, false, false);
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    }
    AppendMenuW(menu, MF_POPUP, UINT_PTR(breeds), text(NK_T_CATS).c_str());
    AppendMenuW(menu, MF_POPUP, UINT_PTR(sizes), text(NK_T_SIZE).c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    add(menu, LETTERS, NK_T_LETTERS, settings::get(L"letters", 1));
    add(menu, CLICK_THROUGH, NK_T_CLICK_THROUGH, settings::get(L"clickThrough", 0));
    add(menu, HIDE_FULLSCREEN, NK_T_HIDE_FULLSCREEN, settings::get(L"hideFullscreen", 1));
    add(menu, SOUND, NK_T_SOUND, settings::get(L"sound", 0));
    add(menu, OPEN_AT_LOGIN, NK_T_OPEN_AT_LOGIN, settings::openAtLogin());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    add(menu, TODAY, NK_T_TODAY);
    add(menu, PHONE, NK_T_PHONE);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    add(menu, UPDATES, NK_T_UPDATES);
    add(menu, ABOUT, NK_T_ABOUT);
    add(menu, QUIT, NK_T_QUIT);

    HWND before = GetForegroundWindow();
    SetForegroundWindow(cats.window); // or the menu would stay open after a click elsewhere
    int picked = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, at.x, at.y, cats.window, nullptr);
    DestroyMenu(menu);
    if (GetForegroundWindow() == cats.window) SetForegroundWindow(before); // back to where the person was typing

    if (picked >= CAT && picked < CAT + NK_BREEDS) {
        settings::set(L"cats", on ^ 1 << (picked - CAT));
        cats.applySettings();
    } else if (picked >= SIZE_ && picked < SIZE_ + 3) {
        settings::set(L"size", picked - SIZE_);
        cats.applySettings();
    }
    switch (picked) {
    case LETTERS: toggle(L"letters", 1); break;
    case CLICK_THROUGH: toggle(L"clickThrough", 0); break;
    case HIDE_FULLSCREEN: toggle(L"hideFullscreen", 1); break;
    case SOUND: toggle(L"sound", 0); break;
    case OPEN_AT_LOGIN: settings::setOpenAtLogin(!settings::openAtLogin()); break;
    case TODAY: showToday(cats); break;
    case PHONE: showPhone(); break;
    case UPDATES: openLink(NK_URL_DOWNLOADS); break;
    case ABOUT: showAbout(); break;
    case QUIT: SendMessageW(cats.window, WM_CLOSE, 0, 0); break;
    }
}

NOTIFYICONDATAW trayIcon() {
    NOTIFYICONDATAW icon{};
    icon.cbSize = sizeof icon;
    icon.hWnd = cats.window;
    icon.uID = 1;
    icon.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    icon.uCallbackMessage = Cats::TRAY;
    icon.uVersion = NOTIFYICON_VERSION_4;
    icon.hIcon = HICON(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(2), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                  GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    wcscpy_s(icon.szTip, L"Neko Desk");
    return icon;
}
void addTrayIcon() {
    NOTIFYICONDATAW icon = trayIcon();
    Shell_NotifyIconW(NIM_ADD, &icon);
    Shell_NotifyIconW(NIM_SETVERSION, &icon);
}

void readOptions() {
    wchar_t locale[LOCALE_NAME_MAX_LENGTH] = L"en";
    LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), locale, LOCALE_NAME_MAX_LENGTH, 0);
    int count;
    wchar_t **args = CommandLineToArgvW(GetCommandLineW(), &count);
    auto value = [&](const wchar_t *name, std::wstring otherwise) {
        for (int i = 1; i + 1 < count; i++)
            if (!wcscmp(args[i], name)) return std::wstring(args[i + 1]);
        return otherwise;
    };
    std::wstring language = value(L"--lang", locale), file = value(L"--script", L"");
    std::string code;
    for (wchar_t c : language) code += char(c);
    launch.language = nk_language(code.c_str());
    launch.speed = _wtof(value(L"--speed", L"1").c_str());
    if (!file.empty()) {
        FILE *in = nullptr;
        if (_wfopen_s(&in, file.c_str(), L"rb") || !in) check(E_INVALIDARG, file.c_str());
        for (int c; (c = fgetc(in)) != EOF;) launch.script += char(c);
        fclose(in);
    }
}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    CreateMutexW(nullptr, TRUE, L"NekoDesk");
    if (GetLastError() == ERROR_ALREADY_EXISTS) { // opening it again brings the greeting back
        AllowSetForegroundWindow(ASFW_ANY);
        PostMessageW(FindWindowW(L"NekoDeskCats", nullptr), RegisterWindowMessageW(L"NekoDeskReopened"), 0, 0);
        return 0;
    }
    readOptions();
    check(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED), L"COM");
    pictures = new Pictures;

    cats.onMenu = showMenu;
    cats.onTray = [](WPARAM w, LPARAM l) {
        if (LOWORD(l) == WM_CONTEXTMENU || LOWORD(l) == NIN_SELECT || LOWORD(l) == NIN_KEYSELECT)
            showMenu({short(LOWORD(w)), short(HIWORD(w))});
    };
    cats.onReopened = [] { showGreeting(cats); };
    cats.onTaskbar = addTrayIcon; // Explorer started again
    cats.start();
    addTrayIcon();
    if (!settings::get(L"greeted", 0)) showGreeting(cats);

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (panelMessage(message)) continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    NOTIFYICONDATAW icon = trayIcon();
    Shell_NotifyIconW(NIM_DELETE, &icon);
    ExitProcess(0);
}
