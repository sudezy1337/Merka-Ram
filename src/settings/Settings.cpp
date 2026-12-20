#include "Settings.h"
#include <QStandardPaths>
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QRegularExpression>
#include <cmath>

QString Settings::directory() {
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
}
static QString path() { return Settings::directory() + "/settings.json"; }

Settings Settings::load(QString &error) {
    Settings s;
    QFile file(path());
    if (!file.exists()) return s;
    if (!file.open(QIODevice::ReadOnly)) { error = file.errorString(); return s; }
    const auto doc = QJsonDocument::fromJson(file.read(65537));
    const auto obj = doc.object();
    bool valid = doc.isObject() && file.size() <= 65536 && obj.value("version").toInt() == 1;
    auto number = [&](const char *key, int &dest, int lo, int hi) {
        if (!obj.contains(key)) return;
        auto v = obj.value(key);
        if (!v.isDouble() || v.toDouble() != v.toInt() || v.toInt() < lo || v.toInt() > hi)
            valid = false;
        else dest = v.toInt();
    };
    auto flag = [&](const char *key, bool &dest) {
        if (!obj.contains(key)) return;
        if (!obj.value(key).isBool()) valid = false;
        else dest = obj.value(key).toBool();
    };
    number("interval", s.interval, 1, 60);
    number("threshold", s.threshold, 50, 99);
    number("cooldown", s.cooldown, 5, 1440);
    number("font", s.font, 9, 16);
    number("shortcut", s.shortcut, 0, 2);
    number("period", s.period, 1, 60);
    valid &= s.period == 1 || s.period == 5 || s.period == 15 || s.period == 60;
    flag("automatic", s.automatic); flag("notify", s.notify); flag("toTray", s.toTray);
    flag("dark", s.dark); flag("compact", s.compact);
    if (obj.contains("language")) s.language = obj.value("language").toString();
    if (obj.contains("accent")) s.accent = obj.value("accent").toString();
    valid &= (s.language == "ru" || s.language == "en") &&
             QRegularExpression("^#[0-9a-fA-F]{6}$").match(s.accent).hasMatch();
    if (valid) return s;
    error = "Настройки повреждены или несовместимы. Восстановлены исходные значения.";
    return {};
}
QString Settings::save() const {
    if (!QDir().mkpath(directory())) return directory();
    QSaveFile file(path());
    if (!file.open(QIODevice::WriteOnly)) return file.errorString();
    QJsonObject obj{{"version",1},{"interval",interval},{"threshold",threshold},{"cooldown",cooldown},
        {"font",font},{"period",period},{"shortcut",shortcut},{"automatic",automatic},
        {"notify",notify},{"toTray",toTray},{"dark",dark},{"compact",compact},
        {"accent",accent},{"language",language}};
    auto data = QJsonDocument(obj).toJson();
    if (file.write(data) != data.size() || !file.commit()) return file.errorString();
    return {};
}
