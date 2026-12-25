#include "App.h"

namespace {
constexpr const wchar_t *kKey = L"Software\\enfpdev\\Neko Desk";
constexpr const wchar_t *kRun = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", *kName = L"Neko Desk";

bool read(const wchar_t *name, DWORD &value) {
    DWORD size = sizeof value;
    return RegGetValueW(HKEY_CURRENT_USER, kKey, name, RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS;
}
} // namespace

int settings::get(const wchar_t *name, int otherwise) {
    DWORD value;
    return read(name, value) ? int(value) : otherwise;
}
void settings::set(const wchar_t *name, int value) {
    RegSetKeyValueW(HKEY_CURRENT_USER, kKey, name, REG_DWORD, &value, sizeof value);
}
bool settings::place(POINT &p) {
    DWORD x, y;
    if (!read(L"placeX", x) || !read(L"placeY", y)) return false;
    p = {LONG(x), LONG(y)};
    return true;
}
void settings::setPlace(POINT p) {
    set(L"placeX", p.x);
    set(L"placeY", p.y);
}
bool settings::openAtLogin() {
    return RegGetValueW(HKEY_CURRENT_USER, kRun, kName, RRF_RT_REG_SZ, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
}
void settings::setOpenAtLogin(bool on) {
    if (!on) {
        RegDeleteKeyValueW(HKEY_CURRENT_USER, kRun, kName);
        return;
    }
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring command = L"\"" + std::wstring(path) + L"\"";
    RegSetKeyValueW(HKEY_CURRENT_USER, kRun, kName, REG_SZ, command.c_str(), DWORD((command.size() + 1) * sizeof(wchar_t)));
}
