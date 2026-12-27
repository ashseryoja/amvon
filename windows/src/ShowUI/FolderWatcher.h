#pragma once
#include <QObject>
#include <QSet>
#include <QThread>
#include <QTimer>

class QFileSystemWatcher;

namespace amvon {

/// Says when something changed in some folders or files. The watching happens on a thread of its own: a drive of the network that went away must not hold up the show.
class FolderWatcher : public QObject {
    Q_OBJECT
public:
    explicit FolderWatcher(QObject *parent = nullptr);
    ~FolderWatcher() override;
    void watch(const QStringList &paths);
    /// Stops watching at once, so that a folder can be moved. `watch` starts again.
    void letGo();
    /// Milliseconds after the last change before it is told: programs write a file in several steps.
    static constexpr int pause = 400;
signals:
    void changed();
private:
    QThread thread;
    QObject *there;
    QFileSystemWatcher *watcher = nullptr;
    QStringList wanted;
    QTimer soon;
};

} // namespace amvon
