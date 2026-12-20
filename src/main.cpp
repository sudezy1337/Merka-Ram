#include "ui/Window.h"
#include <QApplication>
#include <QDir>
#include <QLockFile>
#include <QMessageBox>

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName("Merka");
    app.setOrganizationName("Merka");
    app.setStyle("Fusion");
    app.setWindowIcon(QIcon(":/merka.ico"));
    const QString directory = Settings::directory();
    if (!QDir().mkpath(directory)) {
        QMessageBox::critical(nullptr,"Merka",QObject::tr("Не удалось создать каталог настроек: ") + directory);
        return 1;
    }
    QLockFile lock(directory + "/session.lock");
    lock.setStaleLockTime(0);
    if (!lock.tryLock()) {
        QMessageBox::warning(nullptr,"Merka",lock.error() == QLockFile::LockFailedError
            ? "Мерка уже запущена. Проверьте область уведомлений.\nMerka is already running."
            : "Не удалось создать файл блокировки.\nCannot lock the settings directory.");
        return 1;
    }
    QString warning;
    auto settings = Settings::load(warning);
    Window window(settings);
    window.show();
    if (!window.initialError.isEmpty()) warning += "\n" + window.initialError;
    if (!warning.trimmed().isEmpty()) QMessageBox::warning(&window,"Merka",warning.trimmed());
    return app.exec();
}
