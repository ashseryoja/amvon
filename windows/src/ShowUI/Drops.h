#pragma once
#include "RunningOrder.h"
#include <QMimeData>
#include <QPixmap>
#include <QPointer>
#include <QQuickItem>
#include <QTimer>

namespace amvon {

/// What is being dragged, read once when it comes over a place that may take it.
struct Cargo {
    /// Within this module only: the rows of a playlist, or one playlist of the list.
    static constexpr auto entriesType = "application/x-amvon-entries", playlistType = "application/x-amvon-playlist";
    QString kind;                 ///< slides, entries, playlist, things; empty: nothing for us
    QStringList files;
    QList<MediaItem> media;
    QList<Command> commands;
    QSet<QUuid> entries;
    QUuid playlist;
    static Cargo read(const QMimeData *d);
    /// Files and the files of media, for playlists.
    QStringList paths() const { QStringList r = files; for (const auto &m : media) r.append(m.path); return r; }
};

/// Starts a drag. Returns when it is over.
void drag(QQuickItem *from, std::unique_ptr<QMimeData> data, const QPixmap &picture, Qt::DropActions actions);

/// Lies over a list and tells where something is held and dropped. Scrolls the list while something is held at its edge.
class DropZone : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    /// Of the kinds of `Cargo`.
    Q_PROPERTY(QStringList takes MEMBER kinds)
    Q_PROPERTY(QQuickItem *scrolls MEMBER list)
public:
    explicit DropZone(QQuickItem *parent = nullptr);
    /// What was dropped last.
    static const Cargo &cargo() { return now; }
    static void setCargo(const Cargo &c) { now = c; }
signals:
    void held(qreal x, qreal y, const QString &kind);
    void leaving();
    void dropped(qreal x, qreal y, const QString &kind, bool copying);
protected:
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dragLeaveEvent(QDragLeaveEvent *e) override;
    void dropEvent(QDropEvent *e) override;
private:
    bool answer(QDropEvent *e);
    void creep();
    static Cargo now;
    QStringList kinds;
    QPointer<QQuickItem> list;
    QPointF at;
    QTimer creeping;
};

} // namespace amvon
