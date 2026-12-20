#pragma once
#include "settings/Settings.h"
#include "system/Memory.h"
#include <QMainWindow>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QSystemTrayIcon>
#include <QTimer>
class History;
class QLabel;
class QCheckBox;
class QPushButton;
class Gauge;
class Window final : public QMainWindow {
public:
    explicit Window(Settings settings);
    ~Window() override;
    QString initialError;
protected:
    void changeEvent(QEvent *) override;
    bool nativeEvent(const QByteArray &, void *, qintptr *) override;
private:
    Settings cfg;
    bool english, busy = false;
    QTimer timer;
    QElapsedTimer sinceAttempt;
    bool attempted = false;
    QElapsedTimer session;
    QFutureWatcher<Snapshot> reader;
    QFutureWatcher<TrimResult> cleaner;
    QSystemTrayIcon tray;
    QAction *autoAction;
    QCheckBox *autoCheck;
    QPushButton *clean;
    QLabel *load, *used, *available, *total, *freePages, *commit, *processes, *policy, *result, *errors;
    Gauge *gauge;
    History *history;
    QString t(const char *ru, const char *en) const;
    QWidget *dashboard();
    QWidget *preferences();
    QWidget *visuals();
    QWidget *about();
    void theme();
    void persist();
    void poll();
    void showSample(const Snapshot &s);
    void requestTrim(bool automatic);
    void finishTrim();
    void updatePolicy();
    void openWindow();
    void notify(const QString &message);
    QString format(quint64 bytes, bool mib = false) const;
};
