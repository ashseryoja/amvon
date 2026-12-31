#include "MediaPage.h"
#include "Pages.h"
#include "Core/Desktop.h"
#include "Core/Documents.h"
#include <QDir>
#include <QFileInfo>

using namespace Qt::StringLiterals;

namespace amvon {

void MediaModel::appear() { const auto *j = pages->job(u"media"_s); if (isStale && !j->isRunning() && !j->hasReport()) scanNow(); }
void MediaModel::drop() { isStale = true; scan.reset(); matches.clear(); map.clear(); searched = 0; show(); }
void MediaModel::scanNow()
{
    isStale = false;
    auto &m = pages->model;
    m.context->documents()->saveAll();
    pages->job(u"media"_s)->run(u"Reading presentations"_s, [this, input = MediaScan::Input(m.ws())](const ProgressReport &p, const StopSign &sign) -> std::optional<Report> {
        std::optional<MediaScan> s;
        try { s = MediaScan::run(input, sign, p); } catch (const Stopped &) {}
        work::onMain([&] {
            matches.clear(); map.clear(); searched = 0;
            scan = s;
            show();
            if (const QString q = launch::option("--query"); s && !q.isEmpty()) QTimer::singleShot(100, this, [this, q] { searchIn({q}); });
        });
        return {};
    });
}
void MediaModel::search()
{
    desktop::Choice c;
    c.title = u"Choose a folder to look through"_s; c.button = u"Search"_s; c.folder = true;
    c.start = pages->model.options().mediaFolders.value(0);
    desktop::choose(c, [this](const QStringList &l) { searchIn(l); });
}
void MediaModel::searchIn(const QStringList &folders)
{
    if (!scan || folders.isEmpty()) return;
    pages->model.change([&](InterchangeSettings &s) { s.mediaFolders = folders; });
    pages->job(u"media"_s)->run(u"Looking through folders"_s, [this, folders, missing = scan->missing()](const ProgressReport &p, const StopSign &sign) -> std::optional<Report> {
        MediaSearch found;
        QHash<QString, QList<MediaSearch::Match>> out;
        try {
            for (qsizetype i = 0; i < folders.size(); ++i) { tell(p, u"Looking through “"_s + QFileInfo(folders[i]).fileName() + u"”"_s, i, folders.size()); found.add(folders[i], sign); }
            for (qsizetype i = 0; i < missing.size(); ++i) {
                if (i % 10 == 0) tell(p, u"Comparing"_s, i, missing.size());
                if (const auto l = found.matches(missing[i].reference); !l.isEmpty()) out.insert(missing[i].id(), l);
            }
        } catch (const Stopped &) { return {}; }
        work::onMain([&] {
            matches = out;
            searched = found.fileCount();
            // Only sure matches are chosen beforehand; the rest is for the user to look at.
            for (auto i = out.cbegin(); i != out.cend(); ++i) if (const auto &best = i->first(); !map.contains(i.key()) && (best.quality == MediaSearch::Quality::Confirmed || (best.quality == MediaSearch::Quality::SameName && i->size() == 1))) map.insert(i.key(), best.path);
            show();
        });
        return {};
    });
}
void MediaModel::pick(const QString &id)
{
    if (!scan) return;
    desktop::Choice c;
    for (const auto &i : std::as_const(scan->items)) if (i.id() == id) c.title = u"Choose the file for “"_s + i.name() + u"”"_s;
    c.start = pages->model.options().mediaFolders.value(0);
    desktop::choose(c, [this, id](const QStringList &l) { choose(id, l.value(0)); });
}
void MediaModel::choose(const QString &id, const QString &path) { if (path.isEmpty()) map.remove(id); else map.insert(id, path); show(); }
static QString nameOf(MediaSearch::Quality q)
{
    switch (q) {
    case MediaSearch::Quality::Confirmed: return u"Name and size match"_s;
    case MediaSearch::Quality::SameName: return u"Same name"_s;
    case MediaSearch::Quality::SimilarName: return u"Similar name"_s;
    }
    return {};
}
void MediaModel::show()
{
    QList<RowList::Row> rows;
    away = 0; awayBytes = 0;
    if (scan) {
        const QString base = medialink::key(pages->model.ws().mediaPath()) + u'/';
        for (const auto &i : std::as_const(scan->items)) {
            if (!i.found.isEmpty()) { if (!medialink::key(i.found).startsWith(base)) { ++away; awayBytes += i.bytes; } continue; }
            const auto found = matches.value(i.id());
            const QString file = map.value(i.id());
            QString label = found.isEmpty() ? u"Not found"_s : plural(found.size(), "match", "matches");
            if (!file.isEmpty()) { label = QFileInfo(file).fileName(); for (const auto &x : found) if (x.path == file) label = nameOf(x.quality); }
            QVariantList l;
            for (const auto &x : found.mid(0, 20)) l.append(QVariantMap{{u"title"_s, nameOf(x.quality) + u": "_s + pathTitle(x.path)}, {u"path"_s, x.path}});
            QStringList uses;
            for (const auto &u : i.uses.mid(0, 20)) uses.append(u.title());
            rows.append({i.id(), {i.name(), QDir::toNativeSeparators(i.reference.path()), i.uses.size() == 1 ? uses[0] : uses[0] + u" and "_s + counted(i.uses.size() - 1) + u" more"_s, uses.join(u'\n'), symbol(i.reference.kind), file, label, l}});
        }
    }
    list.setRows(rows);
    emit changed();
}
QString MediaModel::summary() const
{
    if (!scan || scan->items.isEmpty()) return u"No presentation uses pictures, videos or sounds yet."_s;
    return away == 0 ? plural(total(), "file") + u", all inside the workspace."_s : plural(away, "file") + u" of "_s + counted(total()) + u" are kept outside the workspace."_s;
}
QString MediaModel::note() const
{
    if (searched > 0) return plural(searched, "file") + u" looked at, "_s + plural(matches.size(), "match", "matches");
    return !scan || scan->readOnly.isEmpty() ? u"Choose a folder where the files may be"_s : u"Libraries of ProPresenter are left out: "_s + scan->readOnly.join(u", "_s);
}
void MediaModel::relink()
{
    if (!scan || pages->job(u"media"_s)->isRunning()) return;
    pages->job(u"media"_s)->run(u"Relinking"_s, [s = *scan, m = map, c = pages->model.context](const ProgressReport &p, const StopSign &sign) -> std::optional<Report> { return relinker::apply(m, s, c, u"Relink media"_s, sign, p); });
    drop();
}
void MediaModel::gather()
{
    if (!scan || pages->job(u"media"_s)->isRunning()) return;
    pages->job(u"media"_s)->run(u"Copying media"_s, [s = *scan, c = pages->model.context](const ProgressReport &p, const StopSign &sign) -> std::optional<Report> { return relinker::gather(s, c, sign, p); });
    drop();
}

} // namespace amvon
