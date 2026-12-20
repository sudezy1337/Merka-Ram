#pragma once
#include <QString>
struct Settings {
    int interval = 2, threshold = 85, cooldown = 15, font = 11, period = 5, shortcut = 0;
    bool automatic = false, notify = true, toTray = false, dark = true, compact = false;
    QString accent = "#68dab3", language = "ru";
    static QString directory();
    static Settings load(QString &error);
    QString save() const;
};
