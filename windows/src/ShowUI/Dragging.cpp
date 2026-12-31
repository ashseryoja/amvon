#include "Core/Desktop.h"
#include "Drops.h"
#include "LibraryModel.h"
#include "Render/SlideRenderer.h"
#include "ShowModel.h"
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>

// What is dragged from the slides and the sidebar, and what is dropped on them.

namespace amvon {

static QPixmap canvas(const QSizeF &size, qreal ratio) { QPixmap p((size * ratio).toSize()); p.setDevicePixelRatio(ratio); p.fill(Qt::transparent); return p; }
/// Words on a dark pill, for what has no picture.
static QPixmap label(const QString &words, qreal ratio)
{
    QFont font(QGuiApplication::font());
    font.setPixelSize(13);
    const QFontMetricsF m(font);
    const QString t = m.elidedText(words, Qt::ElideMiddle, 260);
    auto p = canvas({m.horizontalAdvance(t) + 24, 28}, ratio);
    QPainter g(&p);
    g.setRenderHint(QPainter::Antialiasing);
    g.setPen(QPen(QColor(255, 255, 255, 40), 1));
    g.setBrush(QColor(30, 30, 30, 235));
    const QRectF r(QPointF(0.5, 0.5), p.deviceIndependentSize() - QSizeF(1, 1));
    g.drawRoundedRect(r, 8, 8);
    g.setFont(font);
    g.setPen(Qt::white);
    g.drawText(r, Qt::AlignCenter, t);
    return p;
}
static qreal ratioOf(QQuickItem *i) { return i && i->window() ? i->window()->effectiveDevicePixelRatio() : 1; }
static std::unique_ptr<QMimeData> filesData(const QStringList &paths)
{
    auto d = std::make_unique<QMimeData>();
    QList<QUrl> urls;
    for (const auto &p : paths) urls.append(QUrl::fromLocalFile(p));
    d->setUrls(urls);
    return d;
}

// MARK: Slides
void ShowModel::dragRow(int row, QQuickItem *from)
{
    const QString id = idAt(row);
    if (id.isEmpty()) return;
    const auto &e = *entry(id);
    dragged = picked.contains(id) ? picked : Cues{id};
    auto data = dragData(targets(id));
    const qreal ratio = ratioOf(from);
    const auto f = facts(e);
    const auto slide = f && f->picture ? f->picture : e.info->slide;
    const double aspect = slide ? slide->size().width / qMax(1.0, slide->size().height) : 16.0 / 9;
    const int several = int(dragged.size());
    auto p = canvas({150 + 8.0, 150 / aspect + 8.0}, ratio);
    {
        QPainter g(&p);
        g.setRenderHint(QPainter::Antialiasing);
        const QRectF r(0, 0, 150, 150 / aspect);
        if (several > 1) { g.setPen(QPen(QColor(255, 255, 255, 60), 1)); g.setBrush(QColor(24, 24, 24)); g.drawRoundedRect(r.translated(7, 7), 8, 8); }
        QPainterPath shape;
        shape.addRoundedRect(r, 8, 8);
        g.fillPath(shape, Qt::black);
        g.save();
        g.setClipPath(shape);
        if (slide) g.drawImage(r, SlideRenderer().draw(*slide, (r.size() * ratio).toSize()));
        g.restore();
        g.setPen(QPen(QColor(255, 255, 255, 90), 1));
        g.setBrush(Qt::NoBrush);
        g.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
        if (several > 1) {
            QFont font(QGuiApplication::font());
            font.setPixelSize(12);
            const QRectF b(r.right() - 30, r.top() + 6, 24, 18);
            g.setPen(Qt::NoPen); g.setBrush(Qt::white); g.drawRoundedRect(b, 9, 9);
            g.setPen(Qt::black); g.setFont(font); g.drawText(b, Qt::AlignCenter, QString::number(several));
        }
    }
    amvon::drag(from, std::move(data), p, Qt::MoveAction | Qt::CopyAction);
    dragged.clear();
    setMark({});
}
void ShowModel::hold(int row, int place)
{
    const QString id = idAt(row);
    setMark(id.isEmpty() || place < 1 || place > 3 ? Mark() : Mark{Mark::Place(place), id});
}
void ShowModel::dropSlides(bool copying)
{
    const Mark at = target;
    const Cues ids = dragged;
    setMark({});
    if (!ids.isEmpty()) drop(ids, at, copying);
}
void ShowModel::dropThings(int row)
{
    setMark({});
    const auto *e = entry(idAt(row));
    if (!e) return;
    const Cargo c = DropZone::cargo();
    const QString id = e->id, cue = e->cueID();
    QList<MediaItem> items = c.media;
    for (const auto &f : c.files) if (const auto m = mediafiles::item(f)) items.append(*m);
    const bool took = attach(items, id);
    QList<ProAction> all;
    for (const auto &x : c.commands) if (const auto a = actions::action(x, *context->workspace())) all.append(*a);
    add(all, {cue});
    if (!took && all.isEmpty()) desktop::beep();
}

// MARK: Sidebar
void LibraryModel::dragRow(int row, QQuickItem *from)
{
    if (row < 0 || row >= rows->list().size()) return;
    const SideRow r = rows->list()[row];
    if (currentPlaylist()) {
        QByteArrayList ids;
        for (const auto &i : itemsOf(row)) ids.append(text(i).toLatin1());
        auto d = std::make_unique<QMimeData>();
        d->setData(QLatin1String(Cargo::entriesType), ids.join('\n'));
        amvon::drag(from, std::move(d), label(ids.size() > 1 ? QStringLiteral("%1 entries").arg(ids.size()) : r.name, ratioOf(from)), Qt::MoveAction);
        return;
    }
    const auto paths = pathsOf(row);
    amvon::drag(from, filesData(paths), label(paths.size() > 1 ? QStringLiteral("%1 presentations").arg(paths.size()) : r.name, ratioOf(from)), Qt::CopyAction);
}
void LibraryModel::dragFound(int row, QQuickItem *from) { if (row >= 0 && row < results.size()) { const auto h = results[row]; amvon::drag(from, filesData({h.path}), label(h.name, ratioOf(from)), Qt::CopyAction); } }
void LibraryModel::dragSource(int row, QQuickItem *from)
{
    if (row < 0 || row >= sources->list().size() || sources->list()[row].kind != u"playlist") return;
    const SideRow r = sources->list()[row];
    auto d = std::make_unique<QMimeData>();
    d->setData(QLatin1String(Cargo::playlistType), r.key.mid(9).toLatin1());
    amvon::drag(from, std::move(d), label(r.name, ratioOf(from)), Qt::MoveAction);
}
bool LibraryModel::takes(int row, const QString &kind) const
{
    if (row < 0 || row >= sources->list().size()) return false;
    const QString to = sources->list()[row].kind;
    return kind == u"things" ? to == u"playlist" || (to == u"library" && !DropZone::cargo().files.isEmpty()) : kind == u"playlist" && (to == u"playlist" || to == u"folder");
}
void LibraryModel::dropOnSource(int row)
{
    const Cargo c = DropZone::cargo();
    if (!takes(row, c.kind)) return;
    const SideRow r = sources->list()[row];
    if (r.kind == u"library") { for (const auto &l : libraries()) if (files::same(l.path, r.key.mid(8))) { bring(dropped(c.files), Library(l)); return; } return; }
    if (r.kind == u"folder") { movePlaylist(c.playlist, {}, r.name); return; }
    const auto id = QUuid::fromString(r.key.mid(9));
    if (c.kind == u"playlist") { if (const auto *p = playlist(id)) movePlaylist(c.playlist, id, std::optional(p->folder)); return; }
    insert(dropped(c.files) + Cargo{{}, {}, c.media, {}, {}, {}}.paths(), id);
}
void LibraryModel::dropOnRow(int row)
{
    const Cargo c = DropZone::cargo();
    if (const auto *p = currentPlaylist()) {
        const auto *i = itemAt(row);
        const QUuid before = i ? i->id : QUuid(), list = p->id;
        if (c.kind == u"entries") moveItems(c.entries, list, before);
        else insert(dropped(c.files) + Cargo{{}, {}, c.media, {}, {}, {}}.paths(), list, before, true);
    } else if (const auto *l = library()) bring(c.files, Library(*l));
}

} // namespace amvon
