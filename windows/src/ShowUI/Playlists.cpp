#include "Playlists.h"
#include "Core/Desktop.h"
#include "Core/MediaFiles.h"
#include "RunningOrder.h"
#include <QDate>
#include <QFileInfo>
#include <QLocale>
#include <QPointer>
#include <algorithm>

namespace amvon {

// MARK: Playlists
QStringList Playlists::folders() const { QStringList r; for (const auto &p : all()) if (p.folder && !r.contains(*p.folder)) r.append(*p.folder); return r; }
QUuid Playlists::add(const QString &name, const std::optional<QString> &folder)
{
    Playlist p;
    p.name = name;
    p.folder = folder;
    change(QStringLiteral("Add playlist"), [&](QList<Playlist> &l) { l.append(p); });
    emit created(p.id);
    return p.id;
}
void Playlists::ask(const std::optional<QString> &folder)
{
    const QString today = QLocale().toString(QDate::currentDate(), QLocale::LongFormat);
    questions->present(Sheet::ask(QStringLiteral("New playlist"), today, QStringLiteral("Create"), [this, folder](const QString &n) { add(n, folder); }));
}
void Playlists::rename(const Playlist &p) { questions->present(Sheet::ask(QStringLiteral("Rename playlist"), p.name, QStringLiteral("Rename"), [this, id = p.id](const QString &n) { change(QStringLiteral("Rename playlist"), id, [&](Playlist &x) { x.name = n; }); })); }
void Playlists::duplicate(const Playlist &p)
{
    Playlist c = p;
    c.id = QUuid::createUuid();
    c.name += QStringLiteral(" copy");
    for (auto &i : c.items) i.id = QUuid::createUuid();
    change(QStringLiteral("Duplicate playlist"), [&](QList<Playlist> &l) { qsizetype at = l.size(); for (qsizetype i = 0; i < l.size(); ++i) if (l[i].id == p.id) { at = i + 1; break; } l.insert(at, c); });
    emit created(c.id);
}
void Playlists::remove(const Playlist &p)
{
    questions->present(Sheet::sure(QStringLiteral("Delete playlist “%1”?").arg(p.name), QStringLiteral("Only the plan is deleted. The presentations stay in their libraries."), QStringLiteral("Delete"),
                              [this, id = p.id, name = p.name] {
                                  change(QStringLiteral("Delete playlist"), [&](QList<Playlist> &l) { l.removeIf([&](const Playlist &x) { return x.id == id; }); });
                                  context->postUndoable(QStringLiteral("“%1” deleted.").arg(name));
                              }));
}
void Playlists::newFolder(const Playlist &p)
{
    questions->present(Sheet::ask(QStringLiteral("New playlist folder"), {}, QStringLiteral("Create"), [this, id = p.id](const QString &n) { move(id, std::optional(n)); }, QStringLiteral("“%1” moves into it.").arg(p.name)));
}
void Playlists::renameFolder(const QString &f)
{
    questions->present(Sheet::ask(QStringLiteral("Rename folder"), f, QStringLiteral("Rename"), [this, f](const QString &n) { renameFolder(f, std::optional(n)); }));
}
void Playlists::renameFolder(const QString &f, const std::optional<QString> &name)
{
    options->change([&](ShowOptions &o) { if (o.closedFolders.removeAll(f) && name && !o.closedFolders.contains(*name)) o.closedFolders.append(*name); });
    change(name ? QStringLiteral("Rename folder") : QStringLiteral("Remove folder"), [&](QList<Playlist> &l) { for (auto &p : l) if (p.folder == f) p.folder = name; });
}
void Playlists::toggleFolder(const QString &f) { options->change([&](ShowOptions &o) { if (!o.closedFolders.removeAll(f)) { o.closedFolders.append(f); o.closedFolders.sort(); } }); emit foldersChanged(); }
void Playlists::move(const QUuid &id, const std::optional<QString> &folder)
{
    change(QStringLiteral("Move playlist"), [&](QList<Playlist> &l) {
        for (qsizetype i = 0; i < l.size(); ++i) {
            if (l[i].id != id || l[i].folder == folder) continue;
            // Into a folder it comes as the last one.
            Playlist p = l.takeAt(i);
            p.folder = folder;
            l.insert(folder ? l.size() : i, p);
            return;
        }
    });
}
void Playlists::move(const QUuid &id, const QUuid &beside, bool after)
{
    const auto *other = find(beside);
    if (id == beside || !other || !find(id)) return;
    change(QStringLiteral("Move playlist"), [&, folder = other->folder](QList<Playlist> &l) {
        const auto placeOf = [&](const QUuid &x) { qsizetype i = 0; while (l[i].id != x) ++i; return i; };
        Playlist p = l.takeAt(placeOf(id));
        p.folder = folder;
        l.insert(placeOf(beside) + (after ? 1 : 0), p);
    });
}

// MARK: Playlist entries
std::optional<PlaylistItem> Playlists::item(const QString &path)
{
    PlaylistItem i;
    i.name = QFileInfo(path).completeBaseName();
    if (path.endsWith(QStringLiteral(".pro"), Qt::CaseInsensitive)) i.content = PlaylistItem::Content::presentation(files::standard(path));
    else if (mediafiles::kind(path)) i.content = PlaylistItem::Content::media(files::standard(path));
    else return std::nullopt;
    return i;
}
bool Playlists::insert(const QStringList &paths, const QUuid &list, const QUuid &before, bool filling)
{
    QList<PlaylistItem> fresh;
    for (const auto &p : paths) if (const auto i = item(p)) fresh.append(*i);
    if (fresh.isEmpty()) return false;
    const auto *p = find(list);
    const bool fills = filling && fresh.size() == 1 && p && std::any_of(p->items.begin(), p->items.end(), [&](const PlaylistItem &i) { return i.id == before && i.content.kind == PlaylistItem::Content::Kind::Placeholder; });
    if (fills) change(QStringLiteral("Fill placeholder"), before, list, [&](PlaylistItem &i) { i.content = fresh.first().content; i.name = fresh.first().name; });
    else { insert(fresh, list, before); }
    emit filesAdded(); // it may be an announcement
    return true;
}
static qsizetype placeOf(const Playlist &p, const QUuid &item) { for (qsizetype i = 0; i < p.items.size(); ++i) if (p.items[i].id == item) return i; return p.items.size(); }
void Playlists::insert(const QList<PlaylistItem> &items, const QUuid &list, const QUuid &before)
{
    change(items.size() == 1 ? QStringLiteral("Add entry") : QStringLiteral("Add entries"), list, [&](Playlist &p) { p.items = p.items.mid(0, placeOf(p, before)) + items + p.items.mid(placeOf(p, before)); });
    emit inserted(list, items);
}
void Playlists::moveItems(const QSet<QUuid> &ids, const QUuid &list, const QUuid &before)
{
    change(ids.size() == 1 ? QStringLiteral("Move entry") : QStringLiteral("Move entries"), list, [&](Playlist &p) { QList<int> from; for (int i = 0; i < p.items.size(); ++i) if (ids.contains(p.items[i].id)) from.append(i); order::move(p.items, from, int(placeOf(p, before))); });
}
void Playlists::moveItems(const QSet<QUuid> &ids, const QUuid &from, const QUuid &to, bool copying)
{
    const auto *p = find(from);
    if (!p || !find(to) || (from == to && !copying)) return;
    QList<PlaylistItem> moved;
    for (const auto &i : p->items) if (ids.contains(i.id)) { moved.append(i); if (copying) moved.last().id = QUuid::createUuid(); }
    if (moved.isEmpty()) return;
    const QString what = moved.size() == 1 ? QStringLiteral(" entry") : QStringLiteral(" entries");
    change((copying ? QStringLiteral("Copy") : QStringLiteral("Move")) + what, [&](QList<Playlist> &l) {
        for (auto &x : l) {
            if (!copying && x.id == from) x.items.removeIf([&](const PlaylistItem &i) { return ids.contains(i.id); });
            if (x.id == to) x.items += moved;
        }
    });
}
void Playlists::removeItems(const QSet<QUuid> &ids, const QUuid &list)
{
    const auto *p = find(list);
    if (!p) return;
    QString one;
    int n = 0;
    for (const auto &i : p->items) if (ids.contains(i.id)) { one = i.name; ++n; }
    if (!n) return;
    change(n == 1 ? QStringLiteral("Remove entry") : QStringLiteral("Remove entries"), list, [&](Playlist &x) { x.items.removeIf([&](const PlaylistItem &i) { return ids.contains(i.id); }); });
    context->postUndoable(n == 1 ? QStringLiteral("“%1” removed.").arg(one) : QStringLiteral("%1 entries removed.").arg(n));
}
void Playlists::addHeader(const QUuid &list, const QUuid &before)
{
    questions->present(Sheet::ask(QStringLiteral("New heading"), {}, QStringLiteral("Add"), [this, list, before](const QString &n) { PlaylistItem i; i.name = n; i.content = PlaylistItem::Content::header(ProColor{0.47, 0.36, 0.72}); insert(QList<PlaylistItem>{i}, list, before); }));
}
void Playlists::addPlaceholder(const QUuid &list, const QUuid &before)
{
    questions->present(Sheet::ask(QStringLiteral("New placeholder"), {}, QStringLiteral("Add"), [this, list, before](const QString &n) { PlaylistItem i; i.name = n; insert(QList<PlaylistItem>{i}, list, before); }, QStringLiteral("Holds a place in the plan until you drop a presentation on it.")));
}
void Playlists::addMedia(const QUuid &list, const QUuid &before) { desktop::choose(mediafiles::choice(QStringLiteral("Add to the playlist"), QStringLiteral("Add"), mediafiles::all, true), [self = QPointer(this), list, before](const QStringList &paths) { if (self) self->insert(paths, list, before); }); }
void Playlists::setColor(const ProColor &c, const QUuid &item, const QUuid &list) { change(QStringLiteral("Change colour"), item, list, [&](PlaylistItem &i) { i.content = PlaylistItem::Content::header(c); }); }
void Playlists::renameItem(const PlaylistItem &i, const QUuid &list)
{
    questions->present(Sheet::ask(QStringLiteral("Rename entry"), i.name, QStringLiteral("Rename"), [this, id = i.id, list](const QString &n) { change(QStringLiteral("Rename entry"), id, list, [&](PlaylistItem &x) { x.name = n; }); }));
}
void Playlists::setArrangement(const QString &path, const std::optional<QString> &id, const QUuid &item, const QUuid &list) { change(QStringLiteral("Choose arrangement"), item, list, [&](PlaylistItem &i) { i.content = PlaylistItem::Content::presentation(path, id.value_or(QString())); }); }

} // namespace amvon
