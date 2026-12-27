#include "Drops.h"
#include <QDrag>
#include <QJsonArray>
#include <QJsonDocument>
#include <QQuickWindow>

namespace amvon {

Cargo DropZone::now;

template<class T> static QList<T> readList(const QByteArray &data)
{
    QList<T> r;
    const auto d = QJsonDocument::fromJson(data);
    const QJsonArray all = d.isArray() ? d.array() : QJsonArray{d.object()};
    for (const auto &j : all) { T x; if (json::read(j, x)) r.append(x); }
    return r;
}
Cargo Cargo::read(const QMimeData *d)
{
    Cargo c;
    if (!d) return c;
    if (d->hasFormat(QLatin1String(DragKind::slides))) c.kind = QStringLiteral("slides");
    else if (d->hasFormat(QLatin1String(entriesType))) {
        c.kind = QStringLiteral("entries");
        for (const auto &id : d->data(QLatin1String(entriesType)).split('\n')) c.entries.insert(QUuid::fromString(QLatin1String(id)));
    } else if (d->hasFormat(QLatin1String(playlistType))) { c.kind = QStringLiteral("playlist"); c.playlist = QUuid::fromString(QLatin1String(d->data(QLatin1String(playlistType)))); }
    else {
        if (d->hasFormat(QLatin1String(DragKind::mediaItem))) c.media = readList<MediaItem>(d->data(QLatin1String(DragKind::mediaItem)));
        else if (d->hasFormat(QLatin1String(DragKind::command))) c.commands = readList<Command>(d->data(QLatin1String(DragKind::command)));
        else for (const auto &u : d->urls()) if (u.isLocalFile()) c.files.append(files::standard(u.toLocalFile()));
        if (!c.media.isEmpty() || !c.commands.isEmpty() || !c.files.isEmpty()) c.kind = QStringLiteral("things");
    }
    return c;
}

void drag(QQuickItem *from, std::unique_ptr<QMimeData> data, const QPixmap &picture, Qt::DropActions actions)
{
    if (!from || !data) return;
    // The system takes the mouse now; the area below would wait for its release for ever.
    if (auto *w = from->window()) if (auto *grabber = w->mouseGrabberItem()) grabber->ungrabMouse();
    auto *d = new QDrag(from);
    d->setMimeData(data.release());
    if (!picture.isNull()) { d->setPixmap(picture); d->setHotSpot({12, 12}); }
    d->exec(actions, actions & Qt::MoveAction ? Qt::MoveAction : Qt::CopyAction);
}

DropZone::DropZone(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemAcceptsDrops);
    creeping.setInterval(16);
    connect(&creeping, &QTimer::timeout, this, &DropZone::creep);
}
bool DropZone::answer(QDropEvent *e)
{
    if (!kinds.contains(now.kind)) { e->ignore(); return false; }
    // Files are only ever copied: a program that is told "moved" deletes its own.
    e->setDropAction(now.kind == u"things" ? Qt::CopyAction : e->proposedAction() == Qt::CopyAction ? Qt::CopyAction : Qt::MoveAction);
    e->accept();
    return true;
}
void DropZone::dragEnterEvent(QDragEnterEvent *e)
{
    now = Cargo::read(e->mimeData());
    if (!answer(e)) return;
    at = e->position();
    emit held(at.x(), at.y(), now.kind);
    if (list) creeping.start();
}
void DropZone::dragMoveEvent(QDragMoveEvent *e) { if (!answer(e)) return; at = e->position(); emit held(at.x(), at.y(), now.kind); }
void DropZone::dragLeaveEvent(QDragLeaveEvent *) { creeping.stop(); emit leaving(); }
void DropZone::dropEvent(QDropEvent *e)
{
    creeping.stop();
    now = Cargo::read(e->mimeData());
    emit leaving();
    if (!answer(e)) return;
    emit dropped(e->position().x(), e->position().y(), now.kind, e->dropAction() == Qt::CopyAction);
}
void DropZone::creep()
{
    if (!list) return;
    const double edge = 36, over = at.y() < edge ? at.y() - edge : at.y() > height() - edge ? at.y() - (height() - edge) : 0;
    if (over == 0) return;
    const double top = list->property("originY").toDouble(), most = top + qMax(0.0, list->property("contentHeight").toDouble() - list->height());
    const double was = list->property("contentY").toDouble(), to = qBound(top, was + over * 0.4, most);
    if (to == was) return;
    list->setProperty("contentY", to);
    emit held(at.x(), at.y(), now.kind);
}

} // namespace amvon
