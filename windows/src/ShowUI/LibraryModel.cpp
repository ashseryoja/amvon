#include "LibraryModel.h"
#include "Core/Words.h"
#include "Core/MediaFiles.h"
#include "Core/Desktop.h"
#include "ShowModel.h"
#include "Render/LiveValues.h"
#include <QDate>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <algorithm>

namespace amvon {

// MARK: Rows
QHash<int, QByteArray> SideList::roleNames() const
{
    return {{KeyRole, "key"}, {KindRole, "kind"}, {NameRole, "name"}, {SymbolRole, "symbol"}, {DetailRole, "detail"}, {ColorRole, "color"}, {PickedRole, "picked"}, {OpenRole, "open"}, {LiveRole, "live"},
            {AnnouncedRole, "announced"}, {AnnouncesRole, "announces"}, {MissingRole, "missing"}, {InsetRole, "inset"}};
}
QVariant SideList::data(const QModelIndex &at, int role) const
{
    if (!at.isValid() || at.row() >= rows.size()) return {};
    const auto &r = rows[at.row()];
    switch (role) {
    case KeyRole: return r.key;
    case KindRole: return r.kind;
    case NameRole: return r.name;
    case SymbolRole: return r.symbol;
    case DetailRole: return r.detail;
    case ColorRole: return r.color;
    case PickedRole: return r.picked;
    case OpenRole: return r.open;
    case LiveRole: return r.live;
    case AnnouncedRole: return r.announced;
    case AnnouncesRole: return r.announces;
    case MissingRole: return r.missing;
    case InsetRole: return r.inset;
    default: return {};
    }
}
void SideList::setRows(const QList<SideRow> &next)
{
    take(next, [](const SideRow &r) { return r.key; }, [](const SideRow &a, const SideRow &b) {
        QList<int> r;
        if (a == b) return r;
        if (a.kind != b.kind) r << KindRole;
        if (a.name != b.name) r << NameRole;
        if (a.symbol != b.symbol) r << SymbolRole;
        if (a.detail != b.detail) r << DetailRole;
        if (a.color != b.color) r << ColorRole;
        if (a.picked != b.picked) r << PickedRole;
        if (a.open != b.open) r << OpenRole;
        if (a.live != b.live) r << LiveRole;
        if (a.announced != b.announced) r << AnnouncedRole;
        if (a.announces != b.announces) r << AnnouncesRole;
        if (a.missing != b.missing) r << MissingRole;
        if (a.inset != b.inset) r << InsetRole;
        return r;
    });
}

static QString baseName(const QString &path) { return QFileInfo(path).completeBaseName(); }

// MARK: Beginning
LibraryModel::LibraryModel(ShowModel *s) : QObject(s), show(s), context(s->context), files_(s->context), sources(new SideList(this)), rows(new SideList(this)), found(new SideList(this))
{
    for (auto *p : {&reader, &seeker, &lister}) p->setMaxThreadCount(1);
    reader.setThreadPriority(QThread::LowPriority);
    files.letGo = [this] { watcher.letGo(); };
    auto *ws = context->workspace();
    connect(ws, &Workspace::librariesChanged, this, &LibraryModel::takeLibraries);
    connect(&ws->playlists, &StoreBase::changed, this, &LibraryModel::playlistsChanged);
    connect(context, &AppContext::reachedEnd, this, &LibraryModel::reachedEnd);
    context->commands()->add([this](const Command &c) {
        const int d = c.kind == Command::Kind::NextSlide ? 1 : c.kind == Command::Kind::PreviousSlide ? -1 : 0;
        if (!d) return false;
        if (auto *a = detoured()) return stepAnnouncement(a, d);
        return between && goOn(d, played);
    });
    connect(&watcher, &FolderWatcher::changed, this, &LibraryModel::refresh);
    // What the folders do not tell, for example a drive of the network, is looked up when the operator comes back.
    if (qGuiApp) connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState st) { if (st == Qt::ApplicationActive) refresh(); });
    for (const auto signal : {&ShowModel::liveChanged, &ShowModel::liveElsewhereChanged, &ShowModel::announcedPathChanged}) connect(show, signal, this, &LibraryModel::buildRows);
    connect(show, &ShowModel::documentChanged, this, [this] {
        // Opened from elsewhere, for example from the screen or by a file: the list follows.
        if (const auto *d = show->document(); d && !openEntry()) mark(d->path(), std::nullopt);
        watchFolders();
        buildRows();
        buildFound();
    });
    connect(context->live(), &LiveState::slideChanged, this, [this] { if (shown.kind == Source::Kind::Playlist) buildRows(); });
    if (const auto last = known(show->options().source)) shown = *last;
    else if (!libraries().isEmpty()) shown = Source::library(libraries().first().path);
    watchFolders();
    buildSources();
    refreshFiles();
    if (shown.kind == Source::Kind::Playlist) { buildRows(); lookForMissing(); }
    reindex();
}
std::optional<LibraryModel::Source> LibraryModel::known(const std::optional<Source> &s) const
{
    if (!s) return std::nullopt;
    if (s->kind == Source::Kind::Playlist) return playlist(s->list) ? s : std::nullopt;
    for (const auto &l : libraries()) if (files::same(l.path, s->path)) return Source::library(l.path);
    // The workspace came from another computer: the library of the same name.
    for (const auto &l : libraries()) if (!l.name.compare(QFileInfo(s->path).fileName(), Qt::CaseInsensitive)) return Source::library(l.path);
    return std::nullopt;
}
LibraryModel::~LibraryModel()
{
    if (stopReading) stopReading->store(true);
    ++asking;
    for (auto *p : {&reader, &seeker, &lister}) { p->clear(); p->waitForDone(); }
}
void LibraryModel::takeLibraries()
{
    if (shown.kind == Source::Kind::Library && !library()) setSource(libraries().isEmpty() ? Source() : Source::library(libraries().first().path));
    else if (shown.kind == Source::Kind::None && !libraries().isEmpty()) setSource(Source::library(libraries().first().path));
    watchFolders();
    buildSources();
    refreshFiles();
    reindex();
    emit contentChanged();
}
void LibraryModel::watchFolders()
{
    const auto *ws = context->workspace();
    QStringList all{ws->librariesPath(), ws->themesPath()};
    for (const auto &l : libraries()) all.append(l.path);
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
    reindex();
    show->refreshTheme();
    lookForMissing();
    QStringList all;
    if (const auto *d = context->documents()->current()) all.append(d->path());
    for (const auto &s : {context->live()->slide(), context->live()->announcement()}) if (s && !s->document.isEmpty() && !all.contains(s->document)) all.append(s->document);
    for (const auto &p : all) if (auto *d = context->documents()->opened(p); d && QFileInfo::exists(p)) d->pickUpOutsideChange();
    watchFolders();
}

// MARK: What is shown
const Library *LibraryModel::library() const { if (shown.kind == Source::Kind::Library) for (const auto &l : libraries()) if (files::same(l.path, shown.path)) return &l; return nullptr; }
const Library *LibraryModel::targetLibrary() const
{
    if (const auto *l = library()) return l;
    for (const auto &l : libraries()) if (!l.isExternal) return &l;
    return libraries().isEmpty() ? nullptr : &libraries().first();
}
QVariantList LibraryModel::libraryNames() const { QVariantList r; for (const auto &l : libraries()) r.append(QVariantMap{{QStringLiteral("name"), l.name}, {QStringLiteral("path"), l.path}}); return r; }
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
    show->setOptions([&](ShowOptions &o) { o.source = s; });
    chosen = {};
    list.clear(); seen.clear();
    // The entry whose slides are open is the chosen one again.
    if (openEntry() && s == Source::playlist(opened->playlist)) chosen.select(text(opened->item));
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
    const auto *d = show->document();
    const auto *p = d && opened ? playlist(opened->playlist) : nullptr;
    if (p) for (const auto &i : p->items) if (i.id == opened->item) return files::same(fileOf(i), d->path()) ? &i : nullptr;
    return nullptr;
}
void LibraryModel::buildSources()
{
    QList<SideRow> r;
    auto add = [&](const QString &key, const char *kind, const QString &name, const char *symbol) -> SideRow & { SideRow s; s.key = key; s.kind = QString::fromLatin1(kind); s.name = name; s.symbol = QString::fromLatin1(symbol); r.append(s); return r.last(); };
    add(QStringLiteral("head libraries"), "head", QStringLiteral("Libraries"), "");
    for (const auto &l : libraries()) add(QStringLiteral("library ") + l.path, "library", l.name, l.isExternal ? "externaldrive" : "folder").picked = shown == Source::library(l.path);
    add(QStringLiteral("head playlists"), "head", QStringLiteral("Playlists"), "");
    auto one = [&](const Playlist &p) -> SideRow & { auto &s = add(QStringLiteral("playlist ") + text(p.id), "playlist", p.name, "list.bullet.rectangle"); s.detail = QString::number(p.items.size()); s.picked = shown == Source::playlist(p.id); return s; };
    if (playlists().isEmpty()) add(QStringLiteral("hint"), "hint", QStringLiteral("Plan a service: songs, clips and headings in order."), "");
    for (const auto &p : playlists()) if (!p.folder) one(p);
    for (const auto &f : folders()) {
        const bool isClosed = show->options().closedFolders.contains(f);
        add(QStringLiteral("folder ") + f, "folder", f, isClosed ? "chevron.right" : "chevron.down");
        if (!isClosed) for (const auto &p : playlists()) if (p.folder == f) one(p).inset = true;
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
void LibraryModel::buildRows()
{
    QList<SideRow> r;
    if (const auto *p = currentPlaylist()) {
        using K = PlaylistItem::Content::Kind;
        const bool onAir = context->live()->slide().has_value() || between;
        const auto *here = opened && opened->playlist == p->id ? openEntry() : nullptr;
        for (const auto &i : p->items) {
            SideRow s;
            s.key = text(i.id);
            s.name = i.name;
            s.kind = i.content.kind == K::Header ? QStringLiteral("header") : i.content.kind == K::Placeholder ? QStringLiteral("placeholder") : i.content.kind == K::Presentation ? QStringLiteral("presentation") : QStringLiteral("media");
            s.color = i.content.kind == K::Header ? i.content.color.color() : QColor(Qt::transparent);
            const auto home = homes.constFind(i.content.path);
            s.missing = !i.content.path.isEmpty() && home != homes.constEnd() && home->isEmpty();
            s.symbol = symbolOf(i, s.missing);
            s.picked = chosen.ids.contains(s.key);
            s.open = &i == here;
            s.live = played && played->item == i.id && onAir;
            s.announced = playedOver && playedOver->item == i.id && !show->announcedPath().isEmpty();
            s.announces = i.content.kind == K::Presentation && isAnnouncement(home != homes.constEnd() && !home->isEmpty() ? *home : i.content.path);
            r.append(s);
        }
    } else {
        const QString open = show->document() ? key(show->document()->path()) : QString();
        const QString onAir = !show->liveElsewhere().isEmpty() ? key(show->liveElsewhere()) : show->liveID().isEmpty() ? QString() : open;
        const QString over = show->announcedPath().isEmpty() ? QString() : key(show->announcedPath());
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
/// On any thread. Empty: it was not found.
static QString whereIs(const PlaylistItem &i, const QList<Library> &all, const AppContext *c)
{
    if (i.content.path.isEmpty()) return {};
    if (i.content.kind == PlaylistItem::Content::Kind::Media) return c->resolve(QUrl::fromLocalFile(i.content.path)).value_or(QString());
    const QString p = Workspace::locate(i.content.path, all);
    return QFileInfo::exists(p) ? p : QString();
}
/// Looking for the files of a plan may take a while when they lie on another computer.
void LibraryModel::lookForMissing()
{
    const auto *p = currentPlaylist();
    if (!p) return;
    lister.start([this, items = p->items, all = libraries(), c = context] {
        QHash<QString, QString> found;
        for (const auto &i : items) if (!i.content.path.isEmpty()) found.insert(i.content.path, whereIs(i, all, c));
        QMetaObject::invokeMethod(this, [this, found] { if (found == homes) return; homes = found; buildRows(); }, Qt::QueuedConnection);
    });
}
QString LibraryModel::fileOf(const PlaylistItem &i) const { return whereIs(i, libraries(), context); }

// MARK: Search
void LibraryModel::reindex()
{
    if (stopReading) stopReading->store(true);
    stopReading = std::make_shared<std::atomic_bool>(false);
    if (!reading) { reading = true; emit indexingChanged(); }
    QStringList planned;
    for (const auto &l : playlists()) for (const auto &i : l.items) if (i.content.kind == PlaylistItem::Content::Kind::Presentation) planned.append(i.content.path);
    reader.start([this, stop = stopReading, planned, all = libraries(), ws = context->workspace()] {
        QStringList paths;
        for (const auto &l : all) { if (stop->load()) return; paths += ws->presentations(l); }
        QStringList both = paths;
        for (const auto &p : planned) both.append(Workspace::locate(p, all));
        both.removeDuplicates();
        const auto announced = index.announcements(both, stop);
        if (stop->load()) return;
        QMetaObject::invokeMethod(this, [this, announced, stop] {
            if (stop->load()) return;
            QSet<QString> set;
            for (const auto &p : announced) set.insert(p.toLower());
            // What is open may have changes that are not in the file yet.
            if (const auto *d = show->document()) { if (d->isAnnouncement()) set.insert(key(d->path())); else set.remove(key(d->path())); }
            if (set != announcing) { announcing = set; buildRows(); }
        }, Qt::QueuedConnection);
        if (!index.update(paths, stop)) return;
        QMetaObject::invokeMethod(this, [this, stop] { if (stop->load()) return; reading = false; emit indexingChanged(); runSearch(); }, Qt::QueuedConnection);
    });
}
void LibraryModel::setQuery(const QString &q) { if (q == asked) return; asked = q; emit queryChanged(); runSearch(); }
void LibraryModel::runSearch()
{
    const quint64 n = ++asking;
    if (asked.trimmed().isEmpty()) { if (!results.isEmpty()) { results.clear(); buildFound(); } return; }
    seeker.clear();
    QSet<QString> here;
    for (const auto &f : std::as_const(list)) here.insert(f.path);
    seeker.start([this, n, q = asked, here] {
        auto hits = index.search(q);
        // Songs of the library being looked at come first within equal matches.
        std::stable_sort(hits.begin(), hits.end(), [&](const SearchHit &a, const SearchHit &b) { return a.score / 100 != b.score / 100 ? a.score / 100 > b.score / 100 : here.contains(a.path) && !here.contains(b.path); });
        QMetaObject::invokeMethod(this, [this, n, hits] { if (n != asking) return; results = hits; buildFound(); }, Qt::QueuedConnection);
    });
}
void LibraryModel::buildFound()
{
    QList<SideRow> r;
    const QString open = show->document() ? key(show->document()->path()) : QString();
    for (const auto &h : std::as_const(results)) {
        SideRow s;
        s.key = h.path;
        s.kind = QStringLiteral("hit");
        s.name = h.name;
        s.symbol = h.slide ? QStringLiteral("Slide %1").arg(h.slide) : QString();
        s.detail = h.snippet;
        s.open = !open.isEmpty() && key(h.path) == open;
        r.append(s);
    }
    found->setRows(r);
}
void LibraryModel::open(const SearchHit &h)
{
    if (!open(h.path)) return;
    if (!h.cue.isEmpty()) for (const auto &e : show->entries()) if (e.info->key == keyOf(h.cue)) { const QString id = e.id; show->select(id); return; }
}
void LibraryModel::findForPick(const QString &words)
{
    if (words.trimmed().isEmpty()) {
        lister.start([this, all = libraries(), ws = context->workspace()] {
            QVariantList r;
            for (const auto &l : all) for (const auto &p : ws->presentations(l)) r.append(QVariantMap{{QStringLiteral("path"), p}, {QStringLiteral("name"), baseName(p)}});
            QMetaObject::invokeMethod(this, [this, r] { emit picksFound(r); }, Qt::QueuedConnection);
        });
        return;
    }
    seeker.start([this, words] {
        QVariantList r;
        for (const auto &h : index.search(words)) r.append(QVariantMap{{QStringLiteral("path"), h.path}, {QStringLiteral("name"), h.name}});
        QMetaObject::invokeMethod(this, [this, r] { emit picksFound(r); }, Qt::QueuedConnection);
    });
}
void LibraryModel::addPicked(const QString &path) { const auto &s = show->sheet(); if (s.kind == Sheet::Kind::Pick) insert(QStringList{path}, s.playlist, s.before); }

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
        if (!d) { show->report(error); continue; }
        d->edit(on ? QStringLiteral("Turn into announcement") : QStringLiteral("Turn into main slides"), [on](ProPresentation &c) { c.setAnnouncement(on); });
        follow(d);
        if (d != show->document() && !d->save()) show->report(d->error());
    }
}

// MARK: Opening
bool LibraryModel::open(const QString &path, const std::optional<Place> &at, const std::optional<QString> &arrangement)
{
    QString error;
    auto *d = context->documents()->document(path, &error);
    if (!d) { show->report(error); return false; }
    between = false;
    opened = at;
    mark(path, at);
    d->setArrangement(at ? arrangement : std::nullopt);
    if (context->ui()->mode() == u"browser") context->ui()->setMode(QStringLiteral("show")); // the slides stand where the page was
    context->documents()->setCurrent(d);
    show->takeKeys();
    buildRows();
    return true;
}
void LibraryModel::noteShown(bool announced) { if (announced) playedOver = opened; else { between = false; played = opened; detour.reset(); } }
void LibraryModel::open(const PlaylistItem &item, const QUuid &list)
{
    const Place at{list, item.id};
    const PlaylistItem i = item;
    using K = PlaylistItem::Content::Kind;
    if (i.content.kind != K::Presentation && i.content.kind != K::Media) return;
    const QString file = fileOf(i);
    if (file.isEmpty()) { context->ui()->notices()->post(QStringLiteral("“%1” was not found. Put its file back, or drop it on the playlist again.").arg(i.name)); return; }
    if (i.content.kind == K::Presentation) open(file, at, i.content.arrangement); else play(i, at);
}
void LibraryModel::play(const PlaylistItem &item, const Place &at)
{
    auto m = mediafiles::item(fileOf(item));
    if (!m) { desktop::beep(); return; }
    played = at;
    between = true;
    detour.reset();
    if (m->kind == MediaItem::Kind::Audio) context->commands()->run(Command::audio(*m));
    else {
        // A clip from the plan is meant to be seen, so the words leave the screen; and it plays once.
        m->isForeground = true;
        m->playback = PlaybackMode::Stop;
        context->commands()->run(Command::clear(OutputLayer::Slide));
        context->commands()->run(Command::media(*m));
    }
    buildRows();
}

// MARK: Going through a playlist
void LibraryModel::reachedEnd(int d) { if (show->continuesPlaylist()) goOn(d, played); }
PresentationDocument *LibraryModel::detoured() const
{
    const auto &a = context->live()->announcement();
    const auto &s = context->live()->slide();
    if (!detour || !a || !files::same(a->document, detour->announcement) || (s ? std::optional(s->stamp) : std::nullopt) != detour->over) return nullptr;
    return context->documents()->opened(a->document);
}
bool LibraryModel::stepAnnouncement(PresentationDocument *d, int direction)
{
    auto *live = context->live();
    if (direction > 0 && builds::advanceAnnouncement(live)) return true;
    if (context->commands()->step(direction, d, true)) return true;
    const auto last = live->announcement() ? std::optional(live->announcement()->stamp) : std::nullopt;
    if (!show->continuesPlaylist() || !goOn(direction, playedOver)) return false;
    if ((live->announcement() ? std::optional(live->announcement()->stamp) : std::nullopt) == last) context->commands()->run(Command::clear(OutputLayer::Announcements));
    return true;
}
/// Shows the next (or previous) entry that has something to show.
bool LibraryModel::goOn(int d, const std::optional<Place> &from)
{
    const auto *p = from ? playlist(from->playlist) : nullptr;
    if (!p) return false;
    const Playlist plan = *p;
    int i = -1;
    for (int k = 0; k < plan.items.size(); ++k) if (plan.items[k].id == from->item) i = k;
    if (i < 0) return false;
    for (i += d; i >= 0 && i < plan.items.size(); i += d) {
        const auto &item = plan.items[i];
        const Place at{plan.id, item.id};
        const QString file = fileOf(item);
        if (file.isEmpty()) continue;
        if (item.content.kind == PlaylistItem::Content::Kind::Media) { play(item, at); return true; }
        if (!open(file, at, item.content.arrangement) || !show->document()) continue;
        auto *doc = show->document();
        const auto seq = doc->sequence();
        int to = -1;
        for (int k = d > 0 ? 0 : int(seq.size()) - 1; k >= 0 && k < seq.size(); k += d) if (seq[k].cue.isEnabled()) { to = k; break; }
        if (to < 0) continue;
        const bool announces = doc->isAnnouncement();
        noteShown(announces);
        if (!context->commands()->show(seq[to].cue.id(), doc, to)) return false;
        const auto &s = context->live()->slide();
        detour = announces ? std::optional(Detour{doc->path(), s ? std::optional(s->stamp) : std::nullopt}) : std::nullopt;
        buildRows();
        return true;
    }
    return false;
}

// MARK: Files
void LibraryModel::attempt(const std::function<bool(QString *)> &f)
{
    QString error;
    if (!f(&error)) show->report(error);
    if (library()) { const auto fresh = chosen; makeRoom(QStringList(fresh.ids.begin(), fresh.ids.end())); chosen = fresh; }
    refresh();
    buildRows();
}
void LibraryModel::newPresentation() { if (targetLibrary()) show->present(Sheet::newPresentation()); }
void LibraryModel::create(const QString &name, const QString &library, const QSizeF &size)
{
    const Library *to = nullptr;
    for (const auto &l : libraries()) if (files::same(l.path, library)) to = &l;
    if (!to) to = targetLibrary();
    if (!to) return;
    const Library l = *to;
    show->dismiss();
    attempt([&](QString *error) {
        auto *d = files.create(name, l, {size.width(), size.height()}, error);
        if (!d) return false;
        setSource(Source::library(l.path));
        opened.reset();
        context->documents()->setCurrent(d);
        chosen.select(d->path());
        return true;
    });
    if (show->count()) show->select(show->entries().first().id);
    show->takeKeys();
}
void LibraryModel::rename(const QString &path)
{
    show->present(Sheet::ask(QStringLiteral("Rename presentation"), baseName(path), QStringLiteral("Rename"), [this, path](const QString &n) {
        attempt([&](QString *error) { const auto to = files.rename(path, n, error); if (to) chosen.select(*to); return to.has_value(); });
    }));
}
void LibraryModel::duplicate(const QStringList &paths)
{
    // The copies lie right behind their originals, which stay chosen and open.
    QStringList made;
    attempt([&](QString *error) { return std::all_of(paths.begin(), paths.end(), [&](const QString &p) { const auto to = files.duplicate(p, {}, error); if (to) made.append(*to); return to.has_value(); }); });
    if (library()) makeRoom(made);
}
void LibraryModel::move(const QStringList &paths, const Library &l) { attempt([&](QString *error) { return std::all_of(paths.begin(), paths.end(), [&](const QString &p) { return files.move(p, l, error).has_value(); }); }); }
QStringList LibraryModel::dropped(const QStringList &paths) const
{
    if (!library() || chosen.ids.size() < 2 || paths.size() != 1 || !chosen.ids.contains(files::standard(paths.first()))) return paths;
    QStringList all;
    for (const auto &f : seen) if (chosen.ids.contains(f.path)) all.append(f.path);
    return all;
}
void LibraryModel::bring(const QStringList &paths, const Library &l)
{
    QSet<QString> homes;
    for (const auto &x : libraries()) homes.insert(key(x.path));
    QStringList all = paths;
    all.removeIf([](const QString &p) { return !p.endsWith(QStringLiteral(".pro"), Qt::CaseInsensitive); });
    if (all.isEmpty()) return;
    const Library to = l;
    attempt([&](QString *error) { return std::all_of(all.begin(), all.end(), [&](const QString &p) { return homes.contains(key(QFileInfo(p).absolutePath())) ? files.move(p, to, error).has_value() : files.duplicate(p, to, error).has_value(); }); });
    if (const auto *now = library(); now && files::same(now->path, to.path)) makeRoom(all);
}
void LibraryModel::trash(const QStringList &paths)
{
    if (paths.isEmpty()) return;
    const bool one = paths.size() == 1;
    const auto &s = context->live()->slide();
    const bool onAir = s && std::any_of(paths.begin(), paths.end(), [&](const QString &p) { return files::same(p, s->document); });
    const QString it = one ? QStringLiteral("it") : QStringLiteral("them");
    show->present(Sheet::sure(one ? QStringLiteral("Move “%1” to the Recycle Bin?").arg(baseName(paths.first())) : QStringLiteral("Move %1 presentations to the Recycle Bin?").arg(paths.size()),
                              (onAir ? QStringLiteral("It is on air now. ") : QString()) + QStringLiteral("You can put %1 back from the Recycle Bin. Playlists that use %1 will show a missing file.").arg(it), QStringLiteral("Move to Recycle Bin"),
                              [this, paths] { attempt([&](QString *error) { return files.trash(paths, error); }); }));
}
void LibraryModel::newLibrary()
{
    show->present(Sheet::ask(QStringLiteral("New library"), {}, QStringLiteral("Create"), [this](const QString &n) { attempt([&](QString *error) { const auto l = files.createLibrary(n, error); if (l) setSource(Source::library(l->path)); return l.has_value(); }); },
                             QStringLiteral("A library is a folder of presentations.")));
}
void LibraryModel::addFolder()
{
    desktop::Choice c;
    c.title = QStringLiteral("Choose a folder with .pro presentations. It stays where it is."); c.button = QStringLiteral("Add"); c.folder = true;
    desktop::choose(c, [self = QPointer(this)](const QStringList &paths) {
        if (self) self->attempt([&](QString *) { self->files.addExternal(paths.first()); self->setSource(Source::library(paths.first())); return true; });
    });
}
void LibraryModel::rename(const Library &l)
{
    show->present(Sheet::ask(QStringLiteral("Rename library"), l.name, QStringLiteral("Rename"), [this, l](const QString &n) { attempt([&](QString *error) { const auto fresh = files.renameLibrary(l, n, error); if (fresh) setSource(Source::library(fresh->path)); return fresh.has_value(); }); }));
}
void LibraryModel::remove(const Library &l)
{
    if (l.isExternal) {
        show->present(Sheet::sure(QStringLiteral("Remove “%1” from Amvon?").arg(l.name), QStringLiteral("The folder and its files stay on disk."), QStringLiteral("Remove"), [this, l] { attempt([&](QString *) { files.removeExternal(l); return true; }); }));
        return;
    }
    const auto n = context->workspace()->presentations(l).size();
    show->present(Sheet::sure(QStringLiteral("Move library “%1” to the Recycle Bin?").arg(l.name), n == 0 ? QStringLiteral("It is empty.") : QStringLiteral("%1 presentation%2 will move with it. You can put the folder back from the Recycle Bin.").arg(n).arg(n == 1 ? QString() : QStringLiteral("s")),
                              QStringLiteral("Move to Recycle Bin"), [this, l] { attempt([&](QString *error) { return files.trashLibrary(l, error); }); }));
}

// MARK: Playlists
QStringList LibraryModel::folders() const { QStringList r; for (const auto &p : playlists()) if (p.folder && !r.contains(*p.folder)) r.append(*p.folder); return r; }
void LibraryModel::playlistsChanged()
{
    // The arrangement of the open entry may have come back with an undo.
    if (const auto *i = openEntry(); i && show->document()->arrangement() != i->content.arrangement) show->document()->setArrangement(i->content.arrangement);
    if (shown.kind == Source::Kind::Playlist && !playlist(shown.list)) { setSource(libraries().isEmpty() ? Source() : Source::library(libraries().first().path)); return; }
    // Entries that came or went with an undo.
    if (const auto *p = currentPlaylist()) { QSet<QString> there; for (const auto &i : p->items) there.insert(text(i.id)); chosen.keep([&](const QString &id) { return there.contains(id); }); }
    buildSources();
    buildRows();
    lookForMissing();
    emit contentChanged();
}
QUuid LibraryModel::addPlaylist(const QString &name, const std::optional<QString> &folder)
{
    Playlist p;
    p.name = name;
    p.folder = folder;
    change(QStringLiteral("Add playlist"), [&](QList<Playlist> &l) { l.append(p); });
    setSource(Source::playlist(p.id));
    return p.id;
}
void LibraryModel::newPlaylist(const std::optional<QString> &folder)
{
    const QString today = QLocale().toString(QDate::currentDate(), QLocale::LongFormat);
    show->present(Sheet::ask(QStringLiteral("New playlist"), today, QStringLiteral("Create"), [this, folder](const QString &n) { addPlaylist(n, folder); }));
}
void LibraryModel::renamePlaylist(const Playlist &p) { show->present(Sheet::ask(QStringLiteral("Rename playlist"), p.name, QStringLiteral("Rename"), [this, id = p.id](const QString &n) { change(QStringLiteral("Rename playlist"), id, [&](Playlist &x) { x.name = n; }); })); }
void LibraryModel::duplicatePlaylist(const Playlist &p)
{
    Playlist c = p;
    c.id = QUuid::createUuid();
    c.name += QStringLiteral(" copy");
    for (auto &i : c.items) i.id = QUuid::createUuid();
    change(QStringLiteral("Duplicate playlist"), [&](QList<Playlist> &l) { qsizetype at = l.size(); for (qsizetype i = 0; i < l.size(); ++i) if (l[i].id == p.id) { at = i + 1; break; } l.insert(at, c); });
    setSource(Source::playlist(c.id));
}
void LibraryModel::deletePlaylist(const Playlist &p)
{
    show->present(Sheet::sure(QStringLiteral("Delete playlist “%1”?").arg(p.name), QStringLiteral("Only the plan is deleted. The presentations stay in their libraries."), QStringLiteral("Delete"),
                              [this, id = p.id, name = p.name] {
                                  change(QStringLiteral("Delete playlist"), [&](QList<Playlist> &l) { l.removeIf([&](const Playlist &x) { return x.id == id; }); });
                                  context->postUndoable(QStringLiteral("“%1” deleted.").arg(name));
                              }));
}
void LibraryModel::newFolder(const Playlist &p)
{
    show->present(Sheet::ask(QStringLiteral("New playlist folder"), {}, QStringLiteral("Create"), [this, id = p.id](const QString &n) { movePlaylist(id, std::optional(n)); }, QStringLiteral("“%1” moves into it.").arg(p.name)));
}
void LibraryModel::renameFolder(const QString &f)
{
    show->present(Sheet::ask(QStringLiteral("Rename folder"), f, QStringLiteral("Rename"), [this, f](const QString &n) { renameFolder(f, std::optional(n)); }));
}
void LibraryModel::renameFolder(const QString &f, const std::optional<QString> &name)
{
    show->setOptions([&](ShowOptions &o) { if (o.closedFolders.removeAll(f) && name && !o.closedFolders.contains(*name)) o.closedFolders.append(*name); });
    change(name ? QStringLiteral("Rename folder") : QStringLiteral("Remove folder"), [&](QList<Playlist> &l) { for (auto &p : l) if (p.folder == f) p.folder = name; });
}
void LibraryModel::toggleFolder(const QString &f) { show->setOptions([&](ShowOptions &o) { if (!o.closedFolders.removeAll(f)) { o.closedFolders.append(f); o.closedFolders.sort(); } }); buildSources(); }
void LibraryModel::movePlaylist(const QUuid &id, const std::optional<QString> &folder)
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
void LibraryModel::movePlaylist(const QUuid &id, const QUuid &beside, bool after)
{
    const auto *other = playlist(beside);
    if (id == beside || !other || !playlist(id)) return;
    change(QStringLiteral("Move playlist"), [&, folder = other->folder](QList<Playlist> &l) {
        const auto placeOf = [&](const QUuid &x) { qsizetype i = 0; while (l[i].id != x) ++i; return i; };
        Playlist p = l.takeAt(placeOf(id));
        p.folder = folder;
        l.insert(placeOf(beside) + (after ? 1 : 0), p);
    });
}

// MARK: Playlist entries
std::optional<PlaylistItem> LibraryModel::item(const QString &path)
{
    PlaylistItem i;
    i.name = baseName(path);
    if (path.endsWith(QStringLiteral(".pro"), Qt::CaseInsensitive)) i.content = PlaylistItem::Content::presentation(files::standard(path));
    else if (mediafiles::kind(path)) i.content = PlaylistItem::Content::media(files::standard(path));
    else return std::nullopt;
    return i;
}
bool LibraryModel::insert(const QStringList &paths, const QUuid &list, const QUuid &before, bool filling)
{
    QList<PlaylistItem> fresh;
    for (const auto &p : paths) if (const auto i = item(p)) fresh.append(*i);
    if (fresh.isEmpty()) return false;
    const auto *p = playlist(list);
    const bool fills = filling && fresh.size() == 1 && p && std::any_of(p->items.begin(), p->items.end(), [&](const PlaylistItem &i) { return i.id == before && i.content.kind == PlaylistItem::Content::Kind::Placeholder; });
    if (fills) change(QStringLiteral("Fill placeholder"), before, list, [&](PlaylistItem &i) { i.content = fresh.first().content; i.name = fresh.first().name; });
    else insert(fresh, list, before);
    reindex(); // it may be an announcement
    return true;
}
static qsizetype placeOf(const Playlist &p, const QUuid &item) { for (qsizetype i = 0; i < p.items.size(); ++i) if (p.items[i].id == item) return i; return p.items.size(); }
void LibraryModel::insert(const QList<PlaylistItem> &items, const QUuid &list, const QUuid &before)
{
    change(items.size() == 1 ? QStringLiteral("Add entry") : QStringLiteral("Add entries"), list, [&](Playlist &p) { p.items = p.items.mid(0, placeOf(p, before)) + items + p.items.mid(placeOf(p, before)); });
    if (shown != Source::playlist(list)) return;
    QSet<QString> fresh;
    for (const auto &i : items) fresh.insert(text(i.id));
    RowSelection r;
    r.select(fresh, items.isEmpty() ? QString() : text(items.last().id));
    setChosen(r);
}
void LibraryModel::moveItems(const QSet<QUuid> &ids, const QUuid &list, const QUuid &before)
{
    change(ids.size() == 1 ? QStringLiteral("Move entry") : QStringLiteral("Move entries"), list, [&](Playlist &p) { QList<int> from; for (int i = 0; i < p.items.size(); ++i) if (ids.contains(p.items[i].id)) from.append(i); order::move(p.items, from, int(placeOf(p, before))); });
}
void LibraryModel::moveItems(const QSet<QUuid> &ids, const QUuid &from, const QUuid &to, bool copying)
{
    const auto *p = playlist(from);
    if (!p || !playlist(to) || (from == to && !copying)) return;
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
void LibraryModel::removeItems(const QSet<QUuid> &ids, const QUuid &list)
{
    const auto *p = playlist(list);
    if (!p) return;
    QString one;
    int n = 0;
    for (const auto &i : p->items) if (ids.contains(i.id)) { one = i.name; ++n; }
    if (!n) return;
    change(n == 1 ? QStringLiteral("Remove entry") : QStringLiteral("Remove entries"), list, [&](Playlist &x) { x.items.removeIf([&](const PlaylistItem &i) { return ids.contains(i.id); }); });
    context->postUndoable(n == 1 ? QStringLiteral("“%1” removed.").arg(one) : QStringLiteral("%1 entries removed.").arg(n));
}
void LibraryModel::addHeader(const QUuid &list, const QUuid &before)
{
    show->present(Sheet::ask(QStringLiteral("New heading"), {}, QStringLiteral("Add"), [this, list, before](const QString &n) { PlaylistItem i; i.name = n; i.content = PlaylistItem::Content::header(ProColor{0.47, 0.36, 0.72}); insert(QList<PlaylistItem>{i}, list, before); }));
}
void LibraryModel::addPlaceholder(const QUuid &list, const QUuid &before)
{
    show->present(Sheet::ask(QStringLiteral("New placeholder"), {}, QStringLiteral("Add"), [this, list, before](const QString &n) { PlaylistItem i; i.name = n; insert(QList<PlaylistItem>{i}, list, before); }, QStringLiteral("Holds a place in the plan until you drop a presentation on it.")));
}
void LibraryModel::addMedia(const QUuid &list, const QUuid &before) { desktop::choose(mediafiles::choice(QStringLiteral("Add to the playlist"), QStringLiteral("Add"), mediafiles::all, true), [self = QPointer(this), list, before](const QStringList &paths) { if (self) self->insert(paths, list, before); }); }
void LibraryModel::setColor(const ProColor &c, const QUuid &item, const QUuid &list) { change(QStringLiteral("Change colour"), item, list, [&](PlaylistItem &i) { i.content = PlaylistItem::Content::header(c); }); }
void LibraryModel::renameItem(const PlaylistItem &i, const QUuid &list)
{
    show->present(Sheet::ask(QStringLiteral("Rename entry"), i.name, QStringLiteral("Rename"), [this, id = i.id, list](const QString &n) { change(QStringLiteral("Rename entry"), id, list, [&](PlaylistItem &x) { x.name = n; }); }));
}
bool LibraryModel::setArrangement(const std::optional<QString> &id, PresentationDocument *d)
{
    if (d != show->document() || !openEntry()) return false;
    const auto at = *opened;
    change(QStringLiteral("Choose arrangement"), at.item, at.playlist, [&](PlaylistItem &i) { i.content = PlaylistItem::Content::presentation(d->path(), id.value_or(QString())); });
    return true;
}

// MARK: Selecting rows
bool LibraryModel::pick(const QString &id, Qt::KeyboardModifiers m)
{
    show->side = ShowModel::Side::Sidebar;
    clicked = Clicked::Row;
    auto next = chosen;
    const bool isPlain = next.click(id, m, [this](const QString &x) { return rows->rowOf(x); }, [this](int row) { return rows->list()[row].key; });
    setChosen(next);
    return isPlain;
}
void LibraryModel::removeChosen()
{
    const auto *p = currentPlaylist();
    if (clicked != Clicked::Row) { if (p && clicked == Clicked::Source) deletePlaylist(Playlist(*p)); else desktop::beep(); return; }
    QSet<QUuid> ids;
    QStringList paths;
    if (p) for (const auto &i : p->items) if (chosen.ids.contains(text(i.id))) ids.insert(i.id);
    if (library()) for (const auto &f : std::as_const(seen)) if (chosen.ids.contains(f.path)) paths.append(f.path);
    if (!ids.isEmpty()) removeItems(ids, p->id); else if (!paths.isEmpty()) trash(paths); else desktop::beep();
}
void LibraryModel::removeRow(int row)
{
    if (row < 0 || row >= rows->list().size()) return;
    if (!chosen.ids.contains(rows->list()[row].key)) setPicked({rows->list()[row].key});
    clicked = Clicked::Row;
    removeChosen();
}
void LibraryModel::removeSource(int row)
{
    const auto *p = row >= 0 && row < sources->list().size() && sources->list()[row].kind == u"playlist" ? playlist(QUuid::fromString(sources->list()[row].key.mid(9))) : nullptr;
    if (p) deletePlaylist(Playlist(*p)); else desktop::beep();
}
const PlaylistItem *LibraryModel::itemAt(int row) const { const auto *p = currentPlaylist(); return p && row >= 0 && row < p->items.size() ? &p->items[row] : nullptr; }
QStringList LibraryModel::pathsOf(int row) const
{
    if (row < 0 || row >= rows->list().size()) return {};
    const QString k = rows->list()[row].key;
    if (!library()) { const auto *i = itemAt(row); return i && i->content.kind == PlaylistItem::Content::Kind::Presentation ? QStringList{i->content.path} : QStringList(); }
    if (!chosen.ids.contains(k)) return {k};
    QStringList r;
    for (const auto &f : seen) if (chosen.ids.contains(f.path)) r.append(f.path);
    return r;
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
    if (row < 0 || row >= sources->list().size()) return;
    const SideRow r = sources->list()[row];
    show->side = ShowModel::Side::Sidebar;
    clicked = r.kind == u"folder" ? Clicked::Folder : Clicked::Source;
    if (r.kind == u"library") setSource(Source::library(r.key.mid(8)));
    else if (r.kind == u"playlist") setSource(Source::playlist(QUuid::fromString(r.key.mid(9))));
    else if (r.kind == u"folder") toggleFolder(r.name);
}
void LibraryModel::clickRow(int row, int modifiers)
{
    if (row < 0 || row >= rows->list().size()) return;
    const QString k = rows->list()[row].key;
    if (!pick(k, Qt::KeyboardModifiers(modifiers))) return;
    if (const auto *i = itemAt(row)) open(PlaylistItem(*i), shown.list); else open(k);
}
void LibraryModel::clickFound(int row) { if (row >= 0 && row < results.size()) open(SearchHit(results[row])); }
bool LibraryModel::openFirst() { return !seen.isEmpty() && open(QString(seen.first().path)); }
bool LibraryModel::openFirstFound() { if (results.isEmpty()) return false; open(SearchHit(results.first())); setQuery({}); return true; }
void LibraryModel::searchEverywhere() { const QString words = part; setFilter({}); setQuery(words); emit focusSearch(); }
void LibraryModel::addPresentations() { if (const auto *p = currentPlaylist()) show->present(Sheet::pick(p->id)); }

} // namespace amvon
