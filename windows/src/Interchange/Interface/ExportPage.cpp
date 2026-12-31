#include "ExportPage.h"
#include "Pages.h"
#include "Core/Desktop.h"
#include "Core/Documents.h"
#include "Interchange/Files/Exporter.h"
#include <QFileInfo>

using namespace Qt::StringLiterals;

namespace amvon {

ExportModel::ExportModel(PagesModel *p) : pages(p)
{
    connect(&p->model.ws().playlists, &StoreBase::changed, this, &ExportModel::changed);
    connect(&p->model.ws(), &Workspace::librariesRead, this, [this] { if (pages->page() == u"export") { read(); show(); } });
}
/// The libraries were read again: new songs come in, and those that are gone cannot be chosen any more.
void ExportModel::read()
{
    const auto &ws = pages->model.ws();
    QSet<QString> there;
    all.clear();
    for (const auto &l : ws.libraries()) if (const auto s = ws.presentations(l); !s.isEmpty()) { all.append({l.name, s}); for (const auto &p : s) there.insert(medialink::key(p)); }
    picked.intersect(there);
}
void ExportModel::appear()
{
    const auto &ws = pages->model.ws();
    read();
    if (picked.isEmpty()) if (auto *d = pages->model.context->documents()->current()) picked = {medialink::key(d->path())};
    if (!ws.playlists.find(list_) && !ws.playlists.items().isEmpty()) list_ = ws.playlists.items().first().id;
    show();
}
void ExportModel::begin(bool playlist)
{
    withPlaylist = playlist;
    if (auto *d = pages->model.context->documents()->current(); d && !playlist) picked = {medialink::key(d->path())};
    pages->open(u"export"_s);
    appear();
}
void ExportModel::show()
{
    const QString q = medialink::key(words.trimmed());
    QList<RowList::Row> rows;
    for (const auto &l : std::as_const(all)) {
        QList<RowList::Row> part;
        bool full = true;
        for (const auto &s : l.songs) {
            const QString name = QFileInfo(s).completeBaseName(), k = medialink::key(s);
            if (!q.isEmpty() && !medialink::key(name).contains(q)) continue;
            const bool on = picked.contains(k);
            full = full && on;
            part.append({s, {false, name, on}});
        }
        if (part.isEmpty()) continue;
        rows.append({u"library:"_s + l.name, {true, l.name, full}});
        rows += part;
    }
    list.setRows(rows);
    emit changed();
}
void ExportModel::toggle(const QString &path) { const QString k = medialink::key(path); if (!picked.remove(k)) picked.insert(k); show(); }
void ExportModel::toggleLibrary(const QString &name)
{
    // Those in sight: a search narrows what the button does.
    QStringList keys;
    bool inside = false, full = true;
    for (const auto &r : list.rows()) {
        if (r.values[0].toBool()) { inside = r.values[1].toString() == name; continue; }
        if (inside) { keys.append(medialink::key(r.key)); full = full && r.values[2].toBool(); }
    }
    for (const auto &k : std::as_const(keys)) if (full) picked.remove(k); else picked.insert(k);
    show();
}
QVariantList ExportModel::playlists() const { QVariantList l; for (const auto &p : pages->model.ws().playlists.items()) l.append(QVariantMap{{u"id"_s, amvon::text(p.id)}, {u"name"_s, p.name}, {u"count"_s, plural(p.items.size(), "item")}}); return l; }
QVariantList ExportModel::formats() const
{
    using F = ExportOptions::Format;
    QVariantList l;
    for (const F f : {F::Pro, F::Bundle, F::Text, F::Pdf, F::Png}) l.append(QVariantMap{{u"id"_s, json::write(f).toString()}, {u"title"_s, title(f)}, {u"symbol"_s, symbol(f)}, {u"help"_s, help(f)}});
    return l;
}
bool ExportModel::isReady() const
{
    if (!withPlaylist) return !picked.isEmpty();
    const auto *p = pages->model.ws().playlists.find(list_);
    return p && !exportrun::songs(*p).isEmpty();
}
void ExportModel::start()
{
    auto &m = pages->model;
    std::optional<Playlist> playlist;
    QList<exportrun::Song> songs;
    if (withPlaylist) { const auto *p = m.ws().playlists.find(list_); if (!p) return; playlist = *p; songs = exportrun::songs(*p); }
    else for (const auto &l : m.ws().libraries()) for (const auto &s : m.ws().presentations(l)) if (picked.contains(medialink::key(s))) songs.append({s, {}});
    if (songs.isEmpty()) return;
    const auto o = m.options().exports;
    const QString name = playlist ? playlist->name : songs.size() == 1 ? QFileInfo(songs[0].path).completeBaseName() : u"Presentations"_s;
    const auto run = [this, songs, playlist, o, theme = m.lookTheme(), c = m.context](const QString &target) {
        pages->job(u"export"_s)->run(u"Exporting"_s, [=](const ProgressReport &p, const StopSign &sign) -> std::optional<Report> { return exportrun::run(songs, playlist, o, theme, target, c, sign, p); });
    };
    if (const auto e = exportrun::singleFile(o.format, songs.size(), playlist.has_value())) { desktop::save(u"Export"_s, name, *e, run); return; }
    desktop::Choice c;
    c.title = u"Choose a folder for the exported files"_s; c.button = u"Export"_s; c.folder = true;
    desktop::choose(c, [run](const QStringList &l) { run(l.value(0)); });
}

} // namespace amvon
