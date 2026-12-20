#include "ui/Window.h"
#include <QApplication>
#include <QComboBox>
#include <QRadioButton>
#include <QSpinBox>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QPushButton>
#include <QTabWidget>
#include <QThread>
#include <QStandardPaths>
#include <QUuid>
#include <cstdio>

template<class Predicate> bool waitFor(Predicate ready) {
    QElapsedTimer time;
    time.start();
    while (!ready() && time.elapsed()<5000) {
        QApplication::processEvents();
        QThread::msleep(10);
    }
    return ready();
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setApplicationName("MerkaTest-"+QUuid::createUuid().toString(QUuid::WithoutBraces));
    QString err;
    auto s = Settings::load(err);
    if (!err.isEmpty() || s.automatic) return 1;
    s.language = "en";
    if (!s.save().isEmpty() || Settings::load(err).language != "en") return 2;
    Window window(s);
    window.show();
    auto load = window.findChild<QLabel*>("load");
    if (!load || !waitFor([&]{return load->text().endsWith('%');})) return 3;
    const auto previews = qEnvironmentVariable("MERKA_PREVIEWS");
    if (!previews.isEmpty())
        window.grab().save(QDir(previews).filePath("overview.png"));
    auto trim = window.findChild<QPushButton*>("primary");
    if (!trim) return 4;
    trim->click();
    QString report;
    if (!waitFor([&]{
        for (auto item : window.findChildren<QLabel*>())
            if (item->text().contains("Merka working set:")) { report = item->text(); return true; }
        return false;
    })) return 5;
    std::puts(report.toUtf8().constData());
    if (!report.contains("request completed") || report.count("Δ") != 2 || report.contains("—")) return 6;
    auto tabs = window.findChild<QTabWidget*>();
    tabs->setCurrentIndex(1);
    if (!previews.isEmpty())
        window.grab().save(QDir(previews).filePath("visuals.png"));
    if (!tabs->tabText(1).contains("Visuals")) return 7;
    auto theme = window.findChild<QComboBox*>("themeChoice");
    auto density = window.findChild<QComboBox*>("densityChoice");
    auto font = window.findChild<QSpinBox*>("textSize");
    auto sky = window.findChild<QRadioButton*>("#79b6ff");
    auto reset = window.findChild<QPushButton*>("resetVisuals");
    if (!theme || !density || !font || !sky || !reset) return 10;
    theme->setCurrentIndex(0);
    density->setCurrentIndex(1);
    font->setValue(16);
    sky->click();
    auto changed = Settings::load(err);
    if (changed.dark || !changed.compact || changed.font!=16 || changed.accent!="#79b6ff") return 11;
    if (qApp->font().pointSize()!=16 || qApp->palette().color(QPalette::Base)!=QColor("#ffffff")) return 12;
    reset->click();
    auto restored = Settings::load(err);
    if (!restored.dark || restored.compact || restored.font!=11 || restored.accent!="#68dab3" ||
        restored.language!="en" || theme->currentIndex()!=1) return 13;
    tabs->setCurrentIndex(3);
    QFile file(Settings::directory()+"/settings.json");
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return 8;
    file.write("{"); file.close();
    if (Settings::load(err).automatic || err.isEmpty()) return 9;
    return 0;
}
