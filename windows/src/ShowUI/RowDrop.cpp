#include "RowDrop.h"
#include "DragPicture.h"
#include "Drops.h"
#include "LibraryModel.h"

namespace amvon {

RowDrop::RowDrop(LibraryModel *l) : QObject(l), library(l) {}

// MARK: Dragging
static std::unique_ptr<QMimeData> filesData(const QStringList &paths)
{
    auto d = std::make_unique<QMimeData>();
    QList<QUrl> urls;
    for (const auto &p : paths) urls.append(QUrl::fromLocalFile(p));
    d->setUrls(urls);
    return d;
}
static std::unique_ptr<QMimeData> own(const char *type, const QByteArray &ids) { auto d = std::make_unique<QMimeData>(); d->setData(QLatin1String(type), ids); return d; }

void RowDrop::dragRow(int row, QQuickItem *from)
{
    const auto *r = library->rows->at(row);
    if (!r) return;
    const QString name = r->name;
    if (library->currentPlaylist()) {
        QByteArrayList ids;
        for (const auto &i : library->itemsOf(row)) ids.append(text(i).toLatin1());
        drag(from, own(Cargo::entriesType, ids.join('\n')), dragpicture::label(ids.size() > 1 ? QStringLiteral("%1 entries").arg(ids.size()) : name, from), Qt::MoveAction | Qt::CopyAction);
        return;
    }
    const auto paths = library->pathsOf(row);
    drag(from, filesData(paths), dragpicture::label(paths.size() > 1 ? QStringLiteral("%1 presentations").arg(paths.size()) : name, from), Qt::CopyAction);
}
void RowDrop::dragFound(int row, QQuickItem *from)
{
    const auto *r = library->search->rows->at(row);
    if (r) drag(from, filesData({r->key}), dragpicture::label(r->name, from), Qt::CopyAction);
}
void RowDrop::dragSource(int row, QQuickItem *from)
{
    const auto *r = library->sources->at(row);
    if (r && r->kind == u"playlist") drag(from, own(Cargo::playlistType, text(r->source().list).toLatin1()), dragpicture::label(r->name, from), Qt::MoveAction);
}

// MARK: Dropping
static QStringList pathsOf(const LibraryModel *library, const Cargo &c) { return library->dropped(c.files) + Cargo{{}, {}, c.media, {}, {}, {}}.paths(); }

int RowDrop::takes(int row, const QString &kind) const
{
    const auto *r = library->sources->at(row);
    if (!r) return 0;
    const Cargo &c = DropZone::cargo();
    if (r->kind == u"library") return kind == u"things" && !c.files.isEmpty();
    if (r->kind == u"folder") return kind == u"playlist";
    if (r->kind != u"playlist") return 0;
    const auto id = r->source().list;
    if (kind == u"playlist") return id == c.playlist ? 0 : 2;
    return kind == u"things" || (kind == u"entries" && library->source().kind == ListSource::Kind::Playlist && library->source().list != id);
}
void RowDrop::dropOnSource(int row, bool after, bool copying)
{
    const Cargo c = DropZone::cargo();
    if (!takes(row, c.kind)) return;
    const SideRow r = *library->sources->at(row);
    if (r.kind == u"library") { if (const auto *l = library->libraries->find(r.source().path)) library->libraries->bring(library->dropped(c.files), Library(*l)); return; }
    auto *plans = library->plans;
    if (r.kind == u"folder") { plans->move(c.playlist, std::optional(r.name)); return; }
    const auto id = r.source().list;
    if (c.kind == u"playlist") plans->move(c.playlist, id, after);
    else if (c.kind == u"entries") plans->moveItems(c.entries, library->source().list, id, copying);
    else plans->insert(pathsOf(library, c), id);
}
bool RowDrop::fills(int row, const QString &kind) const
{
    const auto *i = library->itemAt(row);
    return i && kind == u"things" && i->content.kind == PlaylistItem::Content::Kind::Placeholder && DropZone::cargo().paths().size() == 1;
}
void RowDrop::dropOnRow(int row, bool into)
{
    const Cargo c = DropZone::cargo();
    if (const auto *p = library->currentPlaylist()) {
        const auto *i = library->itemAt(row);
        const QUuid before = i ? i->id : QUuid(), list = p->id;
        if (c.kind == u"entries") library->plans->moveItems(c.entries, list, before);
        else library->plans->insert(pathsOf(library, c), list, before, into);
    } else if (const auto *l = library->library()) library->libraries->bring(c.files, Library(*l));
}

} // namespace amvon
