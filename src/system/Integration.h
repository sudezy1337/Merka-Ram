#pragma once
#include <QString>
namespace Integration {
bool startupEnabled(QString &error);
QString setStartup(bool enabled);
QString setShortcut(quintptr window, int choice);
constexpr int shortcutId = 0x4d52;
}
