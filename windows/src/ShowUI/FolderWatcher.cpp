#include "FolderWatcher.h"
#include <QFileInfo>
#include <QFileSystemWatcher>

namespace amvon {

FolderWatcher::FolderWatcher(QObject *parent) : QObject(parent), there(new QObject)
{
    there->moveToThread(&thread);
    connect(&thread, &QThread::finished, there, &QObject::deleteLater);
    soon.setSingleShot(true);
    soon.setInterval(pause);
    connect(&soon, &QTimer::timeout, this, &FolderWatcher::changed);
    thread.setObjectName(QStringLiteral("Folders"));
    thread.start(QThread::LowPriority);
}
FolderWatcher::~FolderWatcher() { letGo(); thread.quit(); thread.wait(); }

void FolderWatcher::watch(const QStringList &paths)
{
    QStringList next = paths;
    next.removeAll(QString());
    next.removeDuplicates();
    next.sort();
    if (next == wanted) return;
    wanted = next;
    QMetaObject::invokeMethod(there, [this, next] {
        if (!watcher) {
            watcher = new QFileSystemWatcher(there);
            auto tell = [this](const QString &path) {
                // A file that was replaced by a new one is a new file for the system: look at that one from now on.
                if (!watcher->files().contains(path) && !watcher->directories().contains(path) && QFileInfo::exists(path)) watcher->addPath(path);
                QMetaObject::invokeMethod(this, [this] { soon.start(); }, Qt::QueuedConnection);
            };
            connect(watcher, &QFileSystemWatcher::directoryChanged, there, tell);
            connect(watcher, &QFileSystemWatcher::fileChanged, there, tell);
        }
        const QStringList now = watcher->files() + watcher->directories();
        QStringList gone, fresh;
        for (const auto &p : now) if (!next.contains(p)) gone.append(p);
        for (const auto &p : next) if (!now.contains(p) && QFileInfo::exists(p)) fresh.append(p);
        if (!gone.isEmpty()) watcher->removePaths(gone);
        if (!fresh.isEmpty()) watcher->addPaths(fresh);
    }, Qt::QueuedConnection);
}
void FolderWatcher::letGo()
{
    wanted.clear();
    QMetaObject::invokeMethod(there, [this] { delete watcher; watcher = nullptr; }, Qt::BlockingQueuedConnection);
}

} // namespace amvon
