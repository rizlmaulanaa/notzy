#include "window.h"
#include <QApplication>
#include <QDir>
#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QMessageBox>
#include <QStandardPaths>
#include <QUuid>
#include <sys/stat.h>

// A private, watched inbox lets subsequent launches forward files on systems
// that restrict local sockets. Atomic rename publishes each complete request.
static void deliver(Window &win, const QDir &inbox) {
    const auto requests =
        inbox.entryList({"*.json"}, QDir::Files | QDir::NoSymLinks, QDir::Time | QDir::Reversed);
    for (const auto &name : requests) {
        if (!validId(QFileInfo(name).completeBaseName()))
            continue;
        QFile request(inbox.filePath(name));
        if (!request.open(QIODevice::ReadOnly))
            continue;
        auto payload = QJsonDocument::fromJson(request.readAll());
        if (request.error() != QFileDevice::NoError || !request.remove() || !payload.isArray())
            continue;
        for (const auto &item : payload.array()) {
            auto path = item.toString();
            if (QDir::isAbsolutePath(path))
                win.requestOpen(path);
        }
        if (win.isMinimized())
            win.showNormal();
        win.raise();
        win.activateWindow();
    }
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName("Notzy");
    app.setApplicationVersion("1.3.0");
    app.setDesktopFileName("notzy");
    auto dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/notzy/session";
    QDir inbox(dir + "/requests");
    if (!inbox.mkpath(".") || ::chmod(QFile::encodeName(dir), 0700) != 0) {
        QMessageBox::critical(nullptr, "Notzy", "Cannot create private session directory: " + dir);
        return 1;
    }
    QStringList paths;
    for (const auto &path : app.arguments().mid(1))
        paths << QFileInfo(path).absoluteFilePath();
    QLockFile lock(dir + "/session.lock");
    lock.setStaleLockTime(0);
    if (!lock.tryLock()) {
        QString error;
        auto file = inbox.filePath(QUuid::createUuid().toString(QUuid::Id128) + ".json");
        if (lock.error() != QLockFile::LockFailedError ||
            !atomicWrite(file, QJsonDocument(QJsonArray::fromStringList(paths)).toJson(), error)) {
            QMessageBox::warning(nullptr, "Notzy", "Cannot forward launch request. " + error);
            return 1;
        }
        // If the previous process exited during delivery, handle the inbox here.
        if (!lock.tryLock())
            return 0;
        paths.clear();
    }
    Window win(dir, QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/notzy");
    QFileSystemWatcher watcher;
    QTimer fallback;
    auto receive = [&] { deliver(win, inbox); };
    QObject::connect(&watcher, &QFileSystemWatcher::directoryChanged, &win, receive);
    if (!watcher.addPath(inbox.absolutePath())) {
        QObject::connect(&fallback, &QTimer::timeout, &win, receive);
        fallback.start(1000);
    }
    win.show();
    for (auto path : paths)
        win.requestOpen(path);
    receive();
    return app.exec();
}
