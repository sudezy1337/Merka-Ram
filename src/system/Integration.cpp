#include "Integration.h"
#include "Memory.h"
#include <QCoreApplication>
#include <QDir>
#include <windows.h>

namespace {
constexpr auto runKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
QString command() {
    return '"' + QDir::toNativeSeparators(QCoreApplication::applicationFilePath()) + '"';
}
}
bool Integration::startupEnabled(QString &error) {
    wchar_t buffer[32768]{};
    DWORD bytes = sizeof(buffer);
    auto rc = RegGetValueW(HKEY_CURRENT_USER, runKey, L"Merka", RRF_RT_REG_SZ,
                           nullptr, buffer, &bytes);
    if (rc == ERROR_FILE_NOT_FOUND) return false;
    if (rc != ERROR_SUCCESS) error = windowsError(rc);
    return rc == ERROR_SUCCESS && command().compare(QString::fromWCharArray(buffer), Qt::CaseInsensitive) == 0;
}
QString Integration::setStartup(bool enabled) {
    const auto value = command();
    auto rc = enabled
        ? RegSetKeyValueW(HKEY_CURRENT_USER, runKey, L"Merka", REG_SZ, value.utf16(),
                          DWORD((value.size() + 1) * sizeof(wchar_t)))
        : RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, L"Merka");
    if (rc == ERROR_SUCCESS || (!enabled && rc == ERROR_FILE_NOT_FOUND)) return {};
    return windowsError(rc);
}
QString Integration::setShortcut(quintptr window, int choice) {
    const auto hwnd = reinterpret_cast<HWND>(window);
    UnregisterHotKey(hwnd, shortcutId);
    if (choice && !RegisterHotKey(hwnd, shortcutId, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT,
                                  choice == 1 ? 'M' : 'R'))
        return windowsError(GetLastError());
    return {};
}
