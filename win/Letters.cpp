// What a key types with the keyboard layout in use, for the keycap that floats up. The answer is handed on and forgotten.
#include "App.h"

#include <imm.h>

namespace {
constexpr UINT kKeepState = 1 << 2; // ToUnicodeEx leaves accents half typed in other apps alone, from Windows 10 1607

HWND focused() {
    GUITHREADINFO info{};
    info.cbSize = sizeof info;
    return GetGUIThreadInfo(0, &info) && info.hwndFocus ? info.hwndFocus : GetForegroundWindow();
}

/// Whether the Korean input method there is writing Hangul rather than the English letters of the same keys.
bool writesHangul(HWND window) {
    constexpr WPARAM getConversionMode = 1; // of WM_IME_CONTROL; IMC_GETCONVERSIONMODE in immdev.h
    DWORD_PTR mode = 0;
    return SendMessageTimeoutW(ImmGetDefaultIMEWnd(window), WM_IME_CONTROL, getConversionMode, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 10, &mode) &&
           mode & IME_CMODE_NATIVE;
}

/// The two-set keyboard, by virtual key.
wchar_t hangul(UINT key, bool shift) {
    static constexpr wchar_t plain[] = L"ㅁㅠㅊㅇㄷㄹㅎㅗㅑㅓㅏㅣㅡㅜㅐㅔㅂㄱㄴㅅㅕㅍㅈㅌㅛㅋ", doubled[] = L"ㅁㅠㅊㅇㄸㄹㅎㅗㅑㅓㅏㅣㅡㅜㅒㅖㅃㄲㄴㅆㅕㅍㅉㅌㅛㅋ";
    return key >= 'A' && key <= 'Z' ? (shift ? doubled : plain)[key - 'A'] : 0;
}
} // namespace

std::string typedBy(int scan, int e0, bool shift, HKL layout, bool korean) {
    UINT key = MapVirtualKeyExW(UINT(scan) | (e0 ? 0xE000u : 0u), MAPVK_VSC_TO_VK_EX, layout);
    wchar_t letters[8] = {korean ? hangul(key, shift) : wchar_t(0)};
    int count = 1;
    if (!*letters) {
        BYTE state[256] = {};
        if (shift) state[VK_SHIFT] = state[VK_LSHIFT] = 0x80;
        count = std::abs(ToUnicodeEx(key, UINT(scan), state, letters, 8, kKeepState, layout)); // negative for an accent on its own
    }
    if (!count || *letters <= L' ') return {};
    wchar_t capitals[8]; // as on a keycap
    count = LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE, letters, count, capitals, 8, nullptr, nullptr, 0);
    char utf8[32];
    return {utf8, size_t(WideCharToMultiByte(CP_UTF8, 0, capitals, count, utf8, sizeof utf8, nullptr, nullptr))};
}

std::string typedBy(int scan, int e0, bool shift) {
    HWND window = focused();
    HKL layout = GetKeyboardLayout(GetWindowThreadProcessId(window, nullptr));
    return typedBy(scan, e0, shift, layout, PRIMARYLANGID(LOWORD(layout)) == LANG_KOREAN && writesHangul(window));
}
