// What keys type on many layouts, against what is printed on such keyboards.
//   cmake --build build/win --target letters && build/win/Release/letters.exe
// With --now: what the key G types in the window that has the keyboard at the moment.
#include "../../win/App.h"

#include <cstdio>
#include <cstring>

int main(int count, char **options) {
    SetConsoleOutputCP(CP_UTF8);
    if (count > 1 && !std::strcmp(options[1], "--now")) {
        std::printf("%s\n", typedBy(0x22, 0, false).c_str());
        return 0;
    }
    const int row[] = {0x10, 0x11, 0x12, 0x13, 0x14, 0x1E, 0x22, 0x02, 0x1A}; // where a US keyboard has Q W E R T A G 1 [
    struct { const char *name; const wchar_t *layout; bool korean; const char *plain, *shifted; } layouts[] = {
        {"US", L"00000409", false, "Q W E R T A G 1 [ ", "Q W E R T A G ! { "},
        {"Korean", L"00000412", true, "ㅂ ㅈ ㄷ ㄱ ㅅ ㅁ ㅎ 1 [ ", "ㅃ ㅉ ㄸ ㄲ ㅆ ㅁ ㅎ ! { "},
        {"Korean in English", L"00000412", false, "Q W E R T A G 1 [ ", "Q W E R T A G ! { "},
        {"French", L"0000040C", false, "A Z E R T Q G & ^ ", "A Z E R T Q G 1 ¨ "},
        {"German", L"00000407", false, "Q W E R T A G 1 Ü ", "Q W E R T A G ! Ü "},
        {"Russian", L"00000419", false, "Й Ц У К Е Ф П 1 Х ", "Й Ц У К Е Ф П ! Х "},
        {"Dvorak", L"00010409", false, "' , . P Y A I 1 / ", "\" < > P Y A I ! ? "},
    };
    int failed = 0;
    for (auto &l : layouts) {
        HKL layout = LoadKeyboardLayoutW(l.layout, KLF_NOTELLSHELL);
        for (bool shift : {false, true}) {
            std::string all;
            for (int scan : row) all += typedBy(scan, 0, shift, layout, l.korean) + " ";
            bool ok = all == (shift ? l.shifted : l.plain);
            std::printf("%s %s%s : %s\n", ok ? "ok  " : "FAIL", l.name, shift ? " with shift" : "", all.c_str());
            failed += !ok;
        }
    }
    // An accent on the French keyboard, half typed when the cats ask about another key, still lands on the next letter.
    HKL french = LoadKeyboardLayoutW(L"0000040C", KLF_NOTELLSHELL);
    BYTE state[256] = {};
    wchar_t letters[8] = {};
    ToUnicodeEx(VK_OEM_6, 0x1A, state, letters, 8, 0, french); // ^
    typedBy(0x22, 0, false, french, false);
    typedBy(0x1A, 0, false, french, false);
    int made = ToUnicodeEx('E', 0x12, state, letters, 8, 0, french);
    bool ok = made == 1 && letters[0] == L'ê';
    std::printf("%s an accent is left alone : U+%04X\n", ok ? "ok  " : "FAIL", unsigned(letters[0]));
    return failed + !ok;
}
