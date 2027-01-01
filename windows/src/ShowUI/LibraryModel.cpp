#include "LibraryModel.h"
#include "Core/Desktop.h"
#include "Core/MediaFiles.h"
#include "Core/Words.h"
#include "OnAir.h"
#include "SlideSelection.h"
#include <QFileInfo>
#include <QGuiApplication>
#include <QPointer>
#include <algorithm>

namespace amvon {

static QString baseName(const QString &path) { return QFileInfo(path).completeBaseName(); }

// MARK: Beginning
LibraryModel::LibraryModel(AppContext *c, OptionsModel *o, Questions *q, SlideList *s, SlideSelection *picks, const OnAir *a, QObject *parent) : QObject(parent), search(new LibrarySearch(c, this)), libraries(new Libraries(c, q, this)), plans(new Playlists(c, o, q, this)),
    homes(new PlanFiles(c, this)), runner(new PlaylistRunner(c, homes, [o] { return o->continuesPlaylist(); }, [this](const QString &path, const Place &at, const std::optional<QString> &arrangement) { return open(path, at, arrangement) ? slides->document() : nullptr; }, this)),
    drop(new RowDrop(this)), sources(new SideList(this)), rows(new SideList(this)), context(c), options(o), questions(q), slides(s), selection(picks), air(a)
{
    lister.setMaxThreadCount(1);
    libraries->files.letGo = [this] { watcher.letGo(); };
    auto *ws = context->workspace();
    connect(ws, &Workspace::librariesChanged, this, &LibraryModel::takeLibraries);
    connect(&ws->playlists, &StoreBase::changed, this, &LibraryModel::playlistsChanged);
    connect(&watcher, &FolderWatcher::changed, this, &LibraryModel::refresh);
    // What the folders do not tell, for example a drive of the network, is looked up when the operator comes back.
    if (qGuiApp) connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState st) { if (st == Qt::ApplicationActive) refresh(); });
    for (const auto signal : {&OnAir::changed, &OnAir::elsewhereChanged, &OnAir::announcedPathChanged}) connect(air, signal, this, &LibraryModel::buildRows);
    connect(context->live(), &LiveState::slideChanged, this, [this] { if (shown.kind == Source::Kind::Playlist) buildRows(); });
    connect(runner, &PlaylistRunner::changed, this, &LibraryModel::buildRows);
    connect(homes, &PlanFiles::changed, this, &LibraryModel::buildRows);
    connect(libraries, &Libraries::wanted, this, [this](const QString &l) { setSource(Source::library(l)); });
    connect(libraries, &Libraries::renamed, this, [this](const QString &p) { chosen.select(p); });
    connect(libraries, &Libraries::created, this, &LibraryModel::take);
    connect(libraries, &Libraries::changed, this, [this] {
        // What is chosen stays so, also when it was renamed.
        if (library()) { const auto same = chosen; makeRoom(QStringList(same.ids.begin(), same.ids.end())); chosen = same; }
        refresh();
        buildRows();
    });
    connect(libraries, &Libraries::added, this, [this](const QStringList &paths) { if (const auto *l = library(); l && std::any_of(paths.begin(), paths.end(), [&](const QString &p) { return key(p).startsWith(key(l->path) + u'/'); })) makeRoom(paths); });
    connect(plans, &Playlists::foldersChanged, this, &LibraryModel::buildSources);
    connect(plans, &Playlists::filesAdded, search, &LibrarySearch::reindex);
    connect(plans, &Playlists::created, this, [this](const QUuid &p) { setSource(Source::playlist(p)); });
    connect(plans, &Playlists::inserted, this, [this](const QUuid &p, const QList<PlaylistItem> &items) {
        if (shown != Source::playlist(p)) return;
        QSet<QString> fresh;
        for (const auto &i : items) fresh.insert(text(i.id));
        RowSelection r;
        r.select(fresh, items.isEmpty() ? QString() : text(items.last().id));
        setChosen(r);
    });
    connect(search, &LibrarySearch::announcementsRead, this, [this](QSet<QString> set) {
        // What is open may have changes that are not in the file yet.
        if (const auto *d = slides->document()) { if (d->isAnnouncement()) set.insert(key(d->path())); else set.remove(key(d->path())); }
        if (set != announcing) { announcing = set; buildRows(); }
    });
    shown = known(options->now().source).value_or(first());
    watchFolders();
    buildSources();
    refreshFiles();
    if (shown.kind == Source::Kind::Playlist) { buildRows(); lookForMissing(); }
    search->reindex();
}
LibraryModel::~LibraryModel() { lister.clear(); lister.waitForDone(); }
std::optional<LibraryModel::Source> LibraryModel::known(const std::optional<Source> &s) const
{
    if (!s) return std::nullopt;
    if (s->kind == Source::Kind::Playlist) return plans->find(s->list) ? s : std::nullopt;
    if (const auto *l = libraries->find(s->path)) return Source::library(l->path);
    // The workspace came from another computer: the library of the same name.
    for (const auto &l : libraries->all()) if (!l.name.compare(QFileInfo(s->path).fileName(), Qt::CaseInsensitive)) return Source::library(l.path);
    return std::nullopt;
}
void LibraryModel::takeLibraries()
{
    if (shown.kind != Source::Kind::Playlist && !library()) setSource(first());
    watchFolders();
    buildSources();
    refreshFiles();
    search->reindex();
    emit contentChanged();
}
void LibraryModel::watchFolders()
{
    const auto *ws = context->workspace();
    QStringList all{ws->librariesPath(), ws->themesPath()};
    for (const auto &l : libraries->all()) all.append(l.path);
    for (const auto &t : ws->themeNames()) all << ws->themesPath() + u'/' + t << ws->themesPath() + u'/' + t + QStringLiteral("/Theme");
    // A folder tells of files that come and go, not of one that is written over: those that matter are watched by themselves.
    for (const auto &s : {context->live()->slide(), context->live()->announcement()}) if (s) all.append(s->document);
    if (const auto *d = context->documents()->current()) all.append(d->path());
    watcher.watch(all);
}
void LibraryModel::refresh()
{
    context->workspace()->reloadLibraries();
    refreshFiles();
    search->reindex();
    emit refreshed();
    lookForMissing();
    QStringList all;
    if (const auto *d = context->documents()->current()) all.append(d->path());
    for (const auto &s : {context->live()->slide(), context->live()->announcement()}) if (s && !s->document.isEmpty() && !all.contains(s->document)) all.append(s->document);
    for (const auto &p : all) if (auto *d = context->documents()->opened(p); d && QFileInfo::exists(p)) d->pickUpOutsideChange();
    watchFolders();
}
void LibraryModel::playlistsChanged()
{
    // The arrangement of the open entry may have come back with an undo.
    if (const auto *i = openEntry(); i && slides->document()->arrangement() != i->content.arrangement) slides->document()->setArrangement(i->content.arrangement);
    if (shown.kind == Source::Kind::Playlist && !currentPlaylist()) { setSource(first()); return; }
    // Entries that came or went with an undo.
    if (const auto *p = currentPlaylist()) { QSet<QString> there; for (const auto &i : p->items) there.insert(text(i.id)); chosen.keep([&](const QString &id) { return there.contains(id); }); }
    buildSources();
    buildRows();
    lookForMissing();
    emit contentChanged();
}

// MARK: What is shown
QString LibraryModel::targetPath() const { const auto *l = library() ? library() : libraries->home(); return l ? l->path : QString(); }
QVariantList LibraryModel::libraryNames() const { QVariantList r; for (const auto &l : libraries->all()) r.append(QVariantMap{{QStringLiteral("name"), l.name}, {QStringLiteral("path"), l.path}}); return r; }
QString LibraryModel::name() const { if (const auto *l = library()) return l->name; const auto *p = currentPlaylist(); return p ? p->name : QString(); }
QString LibraryModel::heading() const
{
    if (const auto *p = currentPlaylist()) return QStringLiteral("%1 · %2").arg(p->name).arg(p->items.size());
    const auto *l = library();
    if (!l) return {};
    return l->name + QStringLiteral(" · ") + (part.isEmpty() ? QString() : QStringLiteral("%1 of ").arg(seen.size())) + QString::number(list.size());
}
bool LibraryModel::isEmpty() const { const auto *p = currentPlaylist(); return p ? p->items.isEmpty() : list.isEmpty(); }
void LibraryModel::setSource(const Source &s)
{
    if (s == shown) return;
    shown = s;
    options->change([&](ShowOptions &o) { o.source = s; });
    chosen = {};
    list.clear(); seen.clear();
    // The entry whose slides are open is the chosen one again.
    if (const auto *i = openEntry(); i && s == Source::playlist(runner->openPlace()->playlist)) chosen.select(text(i->id));
    if (!part.isEmpty()) { part.clear(); emit filterChanged(); }
    refreshFiles();
    buildSources();
    buildRows();
    lookForMissing();
    emit contentChanged();
}
void LibraryModel::refreshFiles()
{
    const auto *l = library();
    const quint64 n = ++listing;
    if (!l) { takeFiles({}); return; }
    if (!l->isExternal) { takeFiles(context->workspace()->presentations(*l)); return; }
    // A folder outside may be far away: what was seen last time is there at once, and the rest follows.
    if (const auto known = listed.constFind(key(l->path)); known != listed.constEnd()) takeFiles(*known);
    lister.start([this, n, one = *l, ws = context->workspace()] {
        const auto all = ws->presentations(one);
        QMetaObject::invokeMethod(this, [this, n, one, all] { listed.insert(key(one.path), all); if (n == listing) takeFiles(all); }, Qt::QueuedConnection);
    });
}
void LibraryModel::takeFiles(const QStringList &paths)
{
    bool same = paths.size() == list.size();
    for (int i = 0; same && i < paths.size(); ++i) same = paths[i] == list[i].path;
    if (same) return;
    QHash<QString, File> known;
    for (const auto &f : std::as_const(list)) known.insert(f.path, f);
    list.clear();
    for (const auto &p : paths) { auto f = known.value(p); if (f.path.isEmpty()) { const QString n = baseName(p); f = {p, n, SearchText::fold(n), key(p)}; } list.append(f); }
    search->prefer(paths);
    narrow();
    emit contentChanged();
}
void LibraryModel::narrow()
{
    const SearchText wanted(part);
    seen = list;
    if (!wanted.isEmpty()) seen.removeIf([&](const File &f) { return !wanted.matchesFolded(f.folded); });
    // What is out of sight must not be moved or deleted together with what is seen.
    if (library() && !chosen.ids.isEmpty()) { QSet<QString> there; for (const auto &f : std::as_const(seen)) there.insert(f.path); chosen.keep([&](const QString &id) { return there.contains(id); }); }
    buildRows();
}
/// New files show up even when their names do not fit the filter.
void LibraryModel::makeRoom(const QStringList &paths)
{
    const SearchText wanted(part);
    if (!std::all_of(paths.begin(), paths.end(), [&](const QString &p) { return wanted.matches(baseName(p)); })) setFilter({});
}
void LibraryModel::setFilter(const QString &f)
{
    if (f == part) return;
    part = f;
    narrow();
    emit filterChanged();
    emit contentChanged();
    // The song found with the filter stays in sight when the whole list comes back.
    if (f.isEmpty() && chosen.ids.size() == 1) if (const int r = rows->rowOf(*chosen.ids.constBegin()); r >= 0) emit reveal(r, true);
}
void LibraryModel::setChosen(const RowSelection &r)
{
    const bool isSame = r.ids == chosen.ids;
    chosen = r;
    if (isSame) return;
    buildRows();
    if (r.ids.size() == 1) if (const int row = rows->rowOf(*r.ids.constBegin()); row >= 0) emit reveal(row, false);
}
void LibraryModel::mark(const QString &path, const std::optional<Place> &at)
{
    RowSelection r;
    if (const auto *p = currentPlaylist()) r.select(at && at->playlist == p->id ? text(at->item) : QString());
    else for (const auto &f : std::as_const(seen)) if (f.key == key(path)) { r.select(f.path); break; }
    setChosen(r);
}
const PlaylistItem *LibraryModel::openEntry() const
{
    const auto *d = slides->document();
    const auto &at = runner->openPlace();
    const auto *p = d && at ? plans->find(at->playlist) : nullptr;
    if (p) for (const auto &i : p->items) if (i.id == at->item) return files::same(homes->find(i), d->path()) ? &i : nullptr;
    return nullptr;
}
void LibraryModel::buildSources()
{
    QList<SideRow> r;
    auto add = [&](const QString &key, const char *kind, const QString &name, const char *symbol) -> SideRow & { SideRow s; s.key = key; s.kind = QString::fromLatin1(kind); s.name = name; s.symbol = QString::fromLatin1(symbol); r.append(s); return r.last(); };
    add(QStringLiteral("head libraries"), "head", QStringLiteral("Libraries"), "");
    for (const auto &l : libraries->all()) add(QStringLiteral("library ") + l.path, "library", l.name, l.isExternal ? "externaldrive" : "folder").picked = shown == Source::library(l.path);
    add(QStringLiteral("head playlists"), "head", QStringLiteral("Playlists"), "");
    auto one = [&](const Playlist &p) -> SideRow & { auto &s = add(QStringLiteral("playlist ") + text(p.id), "playlist", p.name, "list.bullet.rectangle"); s.detail = QString::number(p.items.size()); s.picked = shown == Source::playlist(p.id); return s; };
    if (plans->all().isEmpty()) add(QStringLiteral("hint"), "hint", QStringLiteral("Plan a service: songs, clips and headings in order."), "");
    for (const auto &p : plans->all()) if (!p.folder) one(p);
    for (const auto &f : plans->folders()) {
        const bool isClosed = plans->isClosed(f);
        add(QStringLiteral("folder ") + f, "folder", f, isClosed ? "chevron.right" : "chevron.down");
        if (!isClosed) for (const auto &p : plans->all()) if (p.folder == f) one(p).inset = true;
    }
    sources->setRows(r);
}
static QString symbolOf(const PlaylistItem &i, bool missing)
{
    using K = PlaylistItem::Content::Kind;
    if (missing) return QStringLiteral("questionmark.folder");
    if (i.content.kind == K::Header || i.content.kind == K::Placeholder) return QStringLiteral("circle.dashed");
    if (i.content.kind == K::Presentation) return QStringLiteral("rectangle.on.rectangle");
    const auto k = mediafiles::kind(i.content.path);
    return k == MediaItem::Kind::Audio ? QStringLiteral("speaker.wave.2") : k == MediaItem::Kind::Video ? QStringLiteral("film") : QStringLiteral("photo");
}
SideRow LibraryModel::rowOf(const PlaylistItem &i, bool isOpen) const
{
    using K = PlaylistItem::Content::Kind;
    const auto isAt = [&](const std::optional<Place> &at) { return at && at->item == i.id; };
    const auto kind = i.content.kind;
    SideRow s;
    s.key = text(i.id);
    s.name = i.name;
    s.kind = kind == K::Header ? QStringLiteral("header") : kind == K::Placeholder ? QStringLiteral("placeholder") : kind == K::Presentation ? QStringLiteral("presentation") : QStringLiteral("media");
    s.color = kind == K::Header ? i.content.color.color() : QColor(Qt::transparent);
    s.missing = homes->isMissing(i.content.path);
    s.symbol = symbolOf(i, s.missing);
    s.picked = chosen.ids.contains(s.key);
    s.open = isOpen;
    s.live = isAt(runner->shownPlace()) && (context->live()->slide() || runner->isBetweenPresentations());
    s.announced = isAt(runner->announcedPlace()) && !air->announcedPath().isEmpty();
    s.announces = kind == K::Presentation && isAnnouncement(homes->home(i.content.path));
    return s;
}
void LibraryModel::buildRows()
{
    QList<SideRow> r;
    if (const auto *p = currentPlaylist()) {
        const auto &at = runner->openPlace();
        const auto *here = at && at->playlist == p->id ? openEntry() : nullptr;
        for (const auto &i : p->items) r.append(rowOf(i, &i == here));
    } else {
        const auto keyOf = [](const QString &path) { return path.isEmpty() ? QString() : key(path); };
        const QString open = slides->document() ? key(slides->document()->path()) : QString(), over = keyOf(air->announcedPath());
        const QString onAir = !air->elsewhere().isEmpty() ? key(air->elsewhere()) : air->liveID().isEmpty() ? QString() : open;
        r.reserve(seen.size());
        for (const auto &f : std::as_const(seen)) {
            SideRow s;
            s.key = f.path;
            s.kind = QStringLiteral("presentation");
            s.name = f.name;
            s.open = f.key == open;
            s.picked = chosen.ids.contains(f.path) || (chosen.ids.isEmpty() && s.open);
            s.live = f.key == onAir;
            s.announced = f.key == over;
            s.announces = announcing.contains(f.key);
            r.append(s);
        }
    }
    rows->setRows(r);
}

// MARK: Announcements
void LibraryModel::follow(PresentationDocument *d)
{
    const QString k = key(d->path());
    const bool on = d->isAnnouncement();
    if (on == announcing.contains(k)) return;
    if (on) announcing.insert(k); else announcing.remove(k);
    buildRows();
}
void LibraryModel::setAnnouncement(bool on, const QStringList &paths)
{
    for (const auto &p : paths) {
        QString error;
        auto *d = context->documents()->document(p, &error);
        if (!d) { questions->report(error); continue; }
        d->edit(on ? QStringLiteral("Turn into announcement") : QStringLiteral("Turn into main slides"), [on](ProPresentation &c) { c.setAnnouncement(on); });
        follow(d);
        if (d != slides->document() && !d->save()) questions->report(d->error());
    }
}

// MARK: Opening
bool LibraryModel::open(const QString &path, const std::optional<Place> &at, const std::optional<QString> &arrangement)
{
    QString error;
    auto *d = context->documents()->document(path, &error);
    if (!d) { questions->report(error); return false; }
    runner->opened(at);
    mark(path, at);
    d->setArrangement(at ? arrangement : std::nullopt);
    if (context->ui()->mode() == u"browser") context->ui()->setMode(QStringLiteral("show")); // the slides stand where the page was
    context->documents()->setCurrent(d);
    emit wantsKeys();
    buildRows();
    return true;
}
void LibraryModel::documentOpened()
{
    // Opened from elsewhere, for example from the screen or by a file: the list follows.
    const auto *d = slides->document();
    if (d && !openEntry()) mark(d->path(), std::nullopt);
    watchFolders();
    buildRows();
    search->setOpen(d ? d->path() : QString());
}
void LibraryModel::take(PresentationDocument *fresh)
{
    setSource(Source::library(QFileInfo(fresh->path()).absolutePath()));
    runner->opened(std::nullopt);
    context->documents()->setCurrent(fresh);
    chosen.select(fresh->path());
    if (slides->count()) selection->select(slides->idAt(0));
    emit wantsKeys();
}
bool LibraryModel::setArrangement(const std::optional<QString> &id, PresentationDocument *d)
{
    if (d != slides->document() || !openEntry()) return false;
    const Place at = *runner->openPlace();
    plans->setArrangement(d->path(), id, at.item, at.playlist);
    return true;
}
void LibraryModel::open(const PlaylistItem &item, const QUuid &list)
{
    const Place at{list, item.id};
    const PlaylistItem i = item;
    using K = PlaylistItem::Content::Kind;
    if (i.content.kind != K::Presentation && i.content.kind != K::Media) return;
    const QString file = homes->find(i);
    if (file.isEmpty()) { context->ui()->notices()->post(QStringLiteral("“%1” was not found. Put its file back, or drop it on the playlist again.").arg(i.name)); return; }
    if (i.content.kind == K::Presentation) open(file, at, i.content.arrangement); else runner->play(i, at);
}
void LibraryModel::open(const SearchHit &h)
{
    if (!open(h.path) || h.cue.isEmpty()) return;
    for (const auto &e : slides->list()) if (e.info->key == ::amvon::keyOf(h.cue)) { const QString id = e.id; selection->select(id); return; }
}
bool LibraryModel::openFirstFound() { if (search->hits().isEmpty()) return false; clickFound(0); search->setQuery({}); return true; }
void LibraryModel::searchEverywhere() { const QString words = part; setFilter({}); search->setQuery(words); emit focusSearch(); }

// MARK: Rows
void LibraryModel::addPresentations() { if (const auto *p = currentPlaylist()) questions->present(Sheet::pick(p->id)); }
void LibraryModel::removeChosen()
{
    const auto *p = currentPlaylist();
    if (clicked != Clicked::Row) { if (p && clicked == Clicked::Source) plans->remove(Playlist(*p)); else desktop::beep(); return; }
    QSet<QUuid> ids;
    QStringList paths;
    if (p) for (const auto &i : p->items) if (chosen.ids.contains(text(i.id))) ids.insert(i.id);
    if (library()) for (const auto &f : std::as_const(seen)) if (chosen.ids.contains(f.path)) paths.append(f.path);
    if (!ids.isEmpty()) plans->removeItems(ids, p->id); else if (!paths.isEmpty()) libraries->trash(paths); else desktop::beep();
}
void LibraryModel::removeRow(int row)
{
    const auto *r = rows->at(row);
    if (!r) return;
    if (!chosen.ids.contains(r->key)) setPicked({r->key});
    clicked = Clicked::Row;
    removeChosen();
}
void LibraryModel::removeSource(int row)
{
    const auto *r = sources->at(row);
    const auto *p = r ? plans->find(r->source().list) : nullptr;
    if (p) plans->remove(Playlist(*p)); else desktop::beep();
}
QStringList LibraryModel::dropped(const QStringList &paths) const
{
    if (!library() || chosen.ids.size() < 2 || paths.size() != 1 || !chosen.ids.contains(files::standard(paths.first()))) return paths;
    QStringList all;
    for (const auto &f : seen) if (chosen.ids.contains(f.path)) all.append(f.path);
    return all;
}
const PlaylistItem *LibraryModel::itemAt(int row) const { const auto *p = currentPlaylist(); return p && row >= 0 && row < p->items.size() ? &p->items[row] : nullptr; }
QStringList LibraryModel::pathsOf(int row) const
{
    const auto *r = rows->at(row);
    if (!r) return {};
    if (!library()) { const auto *i = itemAt(row); return i && i->content.kind == PlaylistItem::Content::Kind::Presentation ? QStringList{i->content.path} : QStringList(); }
    if (!chosen.ids.contains(r->key)) return {r->key};
    QStringList all;
    for (const auto &f : seen) if (chosen.ids.contains(f.path)) all.append(f.path);
    return all;
}
QSet<QUuid> LibraryModel::itemsOf(int row) const
{
    const auto *i = itemAt(row);
    if (!i) return {};
    if (!chosen.ids.contains(text(i->id))) return {i->id};
    QSet<QUuid> r;
    for (const auto &c : chosen.ids) r.insert(QUuid::fromString(c));
    return r;
}
void LibraryModel::clickSource(int row)
{
    const auto *at = sources->at(row);
    if (!at) return;
    const SideRow r = *at;
    emit touched();
    const bool isFolder = r.kind == u"folder";
    clicked = isFolder ? Clicked::Folder : Clicked::Source;
    if (isFolder) plans->toggleFolder(r.name);
    else if (const auto s = r.source(); s.kind != Source::Kind::None) setSource(s);
}
void LibraryModel::clickRow(int row, int modifiers)
{
    const auto *r = rows->at(row);
    if (!r) return;
    const QString id = r->key;
    emit touched();
    clicked = Clicked::Row;
    auto next = chosen;
    const bool isPlain = next.click(id, Qt::KeyboardModifiers(modifiers), [this](const QString &x) { return rows->rowOf(x); }, [this](int i) { return rows->list()[i].key; });
    setChosen(next);
    if (!isPlain) return;
    if (const auto *i = itemAt(row)) open(PlaylistItem(*i), shown.list); else open(id);
}

} // namespace amvon
