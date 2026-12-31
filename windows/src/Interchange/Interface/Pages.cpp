#include "Pages.h"
#include "Core/Documents.h"
#include "Interchange/DeckBuilder.h"
#include "Interchange/Files/Documents.h"
#include "Interchange/Files/Exporter.h"
#include "Core/Desktop.h"
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QQmlEngine>

using namespace Qt::StringLiterals;

namespace amvon {

using Level = Report::Level;
using propresenter::Category;
using propresenter::Source;

/// “~/Movies/a.mp4” on a Mac, “C:\Users\…” as it is elsewhere.
static QString shown(const QString &path)
{
#ifndef Q_OS_WIN
    if (const QString home = QDir::homePath(); path.startsWith(home + u'/')) return u'~' + path.mid(home.size());
#endif
    return QDir::toNativeSeparators(path);
}

// MARK: From ProPresenter

void SourceModel::find()
{
    if (looked) return;
    looked = true;
    if (const QString p = launch::option("--source"); !p.isEmpty()) { if (Source::looksLikeWorkspace(p)) all = {Source(p)}; }
    else for (const auto &s : Source::discover()) if (!all.contains(s)) all.append(s);
    if (!source && !all.isEmpty()) source = all.first();
    emit changed();
    read();
}
void SourceModel::choose()
{
    desktop::Choice c;
    c.title = u"Choose the workspace folder of ProPresenter: it holds Libraries and Configuration"_s;
    c.folder = true;
    desktop::choose(c, [this](const QStringList &l) {
        const auto s = Source::inside(l.value(0));
        problem = s ? QString() : Failure(Failure::Kind::NoProPresenter, QFileInfo(l.value(0)).fileName()).text();
        if (!s) { emit changed(); if (inventory) pages->model.context->ui()->notices()->post(problem); return; }
        if (!all.contains(*s)) all.append(*s);
        use(s->root);
    });
}
void SourceModel::use(const QString &root)
{
    if (source && source->root == root && inventory) return;
    for (const auto &s : std::as_const(all)) if (s.root == root) { source = s; inventory.reset(); }
    emit changed();
    read();
}
void SourceModel::read()
{
    if (!source || inventory) return;
    pages->job(u"propresenter"_s)->run(u"Reading the workspace"_s, [this, s = *source](const ProgressReport &p, const StopSign &sign) -> std::optional<Report> {
        const auto i = s.inventory(sign, p);
        work::onMain([&] {
            if (source != s) return;
            inventory = i;
            options.libraries.emplace();
            for (const auto &l : i.libraries) options.libraries->insert(l.name);
            emit changed(); emit optionsChanged();
            if (launch::runs()) QTimer::singleShot(100, this, &SourceModel::start);
        });
        return {};
    });
}
int SourceModel::count(Category c) const
{
    if (!inventory) return 0;
    return c == Category::Libraries ? inventory->presentationCount() : c == Category::Themes ? int(inventory->themes.size()) : inventory->counts.value(c);
}
QVariantList SourceModel::sources() const { QVariantList l; for (const auto &s : all) l.append(QVariantMap{{u"name"_s, s.name()}, {u"root"_s, s.root}}); return l; }
QVariantList SourceModel::libraries() const { QVariantList l; if (inventory) for (const auto &x : inventory->libraries) l.append(QVariantMap{{u"name"_s, x.name}, {u"count"_s, counted(x.presentations.size())}}); return l; }
QVariantList SourceModel::parts() const
{
    QVariantList l;
    for (const auto c : propresenter::allCategories) if (c != Category::Libraries && count(c) > 0) l.append(QVariantMap{{u"id"_s, int(c)}, {u"title"_s, propresenter::title(c)}, {u"symbol"_s, propresenter::symbol(c)}, {u"count"_s, counted(count(c))}});
    return l;
}
QString SourceModel::nothing() const
{
    QStringList l;
    if (inventory) for (const auto c : propresenter::allCategories) if (c != Category::Libraries && count(c) == 0) l.append(propresenter::title(c).toLower());
    return l.isEmpty() ? QString() : u"None there: "_s + l.join(u", "_s);
}
QString SourceModel::media() const { return !inventory || inventory->mediaFiles.isEmpty() ? QString() : u"Copy "_s + plural(inventory->mediaFiles.size(), "media file") + u" too, "_s + byteSize(inventory->mediaBytes); }
QString SourceModel::macros() const { return !inventory || inventory->missingMacros.isEmpty() ? QString() : u"Add empty macros for "_s + counted(inventory->missingMacros.size()) + u" that slides call but ProPresenter lost"_s; }
QString SourceModel::note() const { return !inventory || inventory->damaged.isEmpty() ? u"ProPresenter’s own files stay as they are"_s : plural(inventory->damaged.size(), "file") + u" cannot be read"_s; }
void SourceModel::toggleLibrary(const QString &name)
{
    if (!options.libraries) options.libraries.emplace();
    if (!options.libraries->remove(name)) options.libraries->insert(name);
    emit optionsChanged();
}
void SourceModel::togglePart(int part)
{
    if (!options.categories.remove(Category(part))) options.categories.insert(Category(part));
    emit optionsChanged();
}
void SourceModel::start()
{
    if (!source || !inventory) return;
    auto o = options;
    if (o.libraries && o.libraries->isEmpty()) o.categories.remove(Category::Libraries);
    pages->job(u"propresenter"_s)->run(u"Copying"_s, [s = *source, i = *inventory, o, c = pages->model.context](const ProgressReport &p, const StopSign &sign) -> std::optional<Report> {
        return propresenter::import(s, i, o, c, sign, p);
    }, [this](const Report &) { pages->model.loadThemes(); });
}

// MARK: Pasted text

DraftModel::DraftModel(PagesModel *p) : pages(p)
{
    wait.setSingleShot(true);
    wait.setInterval(150);
    connect(&wait, &QTimer::timeout, this, &DraftModel::update);
    connect(this, &DraftModel::changed, &wait, qOverload<>(&QTimer::start));
    connect(this, &DraftModel::changed, this, &DraftModel::slidesChanged);
}
QString DraftModel::name(const LyricDeck &d) const
{
    if (const QString t = title.trimmed(); !t.isEmpty()) return t;
    if (d.title) return *d.title;
    if (!d.sections.isEmpty() && !d.sections[0].slides.isEmpty()) for (const auto &t : d.sections[0].slides[0]) if (!t.isEmpty()) return t.section(u'\n', 0, 0).left(60);
    return u"Untitled"_s;
}
void DraftModel::update()
{
    auto &m = pages->model;
    const auto theme = m.themeSlide(m.options().lyricTheme);
    struct Made { LyricDeck deck; QList<RowList::Row> rows; };
    const int mine = ++round;
    QHash<QString, QVariant> old;
    for (const auto &r : list.rows()) old.insert(r.key, r.values[0]);
    work::run(this, {}, [text = text, second = second, o = m.options().lyrics, theme, groups = m.ws().groupColors.items(), old] {
        Made x{lyrics::parse(text, second, o), {}};
        if (x.deck.slideCount() == 0) return x;
        auto p = DeckBuilder(theme, groups).presentation({}, x.deck);
        p.setSelectedArrangementID(std::nullopt);
        QHash<QString, int> seen;
        const size_t look = theme ? qHash(theme->raw.encoded()) : 0;
        for (const auto &s : exporter::slides(p, {}, {}, {})) {
            QStringList words;
            for (const auto &e : s.slide.elements()) if (const QString t = plain::text(e); !t.isEmpty()) words.append(e.name() + u'\t' + t);
            // A slide with the same words is the same slide, so typing draws only the one that changed.
            const QString content = QString::number(qHash(words.join(u'\n'), look), 36), key = content + u'.' + QString::number(++seen[content]);
            for (auto &w : words) w = w.section(u'\t', 1);
            x.rows.append({key, {old.value(key, QVariant::fromValue(s.slide)), s.group, words.join(u", "_s)}});
        }
        return x;
    }, [this, mine](const Made &x) { if (mine != round) return; made = x.deck; list.setRows(x.rows); emit slidesChanged(); });
}
void DraftModel::appear() { if (const QString q = launch::option("--query"); !q.isEmpty() && text.isEmpty()) try { text = textimport::text(q); emit changed(); } catch (const Failure &) {} }
void DraftModel::load()
{
    desktop::Choice c;
    c.title = u"Choose a text, RTF or Word file"_s;
    c.kinds = u"Texts"_s;
    c.endings = textimport::extensions();
    desktop::choose(c, [this](const QStringList &l) {
        const QString path = l.value(0);
        work::run(this, {}, [path] { return textimport::text(path); }, [this, path](const QString &t) {
            text = t;
            if (title.isEmpty()) title = QFileInfo(path).completeBaseName();
            emit changed();
        }, [this, path](const QString &why) { Report r(u"Text from a file"_s); r.add(Level::Failed, QFileInfo(path).fileName(), why); pages->job(u"text"_s)->setReport(r); });
    });
}
void DraftModel::create()
{
    auto &m = pages->model;
    const auto deck = lyrics::parse(text, second, m.options().lyrics);
    if (deck.slideCount() == 0) return;
    const QString called = name(deck), library = m.library();
    pages->job(u"text"_s)->run(u"Making slides"_s, [this, deck, called, library, theme = m.themeSlide(m.options().lyricTheme), groups = m.ws().groupColors.items(), ws = &m.ws()](const ProgressReport &, const StopSign &) -> std::optional<Report> {
        Report r(u"New presentation"_s);
        const auto p = DeckBuilder(theme, groups).presentation(called, deck);
        try {
            const QString path = work::onMain([&] { return addPresentation(*ws, p, library); });
            r.add(Level::Done, u"“"_s + QFileInfo(path).completeBaseName() + u"”"_s, plural(deck.slideCount(), "slide") + u" in “"_s + library + u"”."_s);
            r.opens = r.location = path;
            work::onMain([&] { title = text = second = QString(); emit changed(); });
        } catch (const Failure &e) { r.add(Level::Failed, called, e.text()); }
        return r;
    });
}

// MARK: Files

void FilesModel::appear() { if (const QString q = launch::option("--query"); !q.isEmpty() && count() == 0 && !pages->job(u"files"_s)->hasReport()) add({q}, [this] { if (launch::runs()) start(); }); }
void FilesModel::choose()
{
    desktop::Choice c;
    c.title = u"Choose texts, slides, PDFs, pictures, presentations or bundles"_s;
    c.kinds = u"Files Amvon can import"_s;
    c.endings = QStringList(textimport::extensions()) + QStringList{u"pptx"_s, u"ppsx"_s, u"pdf"_s, u"pro"_s, u"zip"_s, u"usfm"_s, u"sfm"_s, u"osis"_s, u"xml"_s, u"spb"_s, u"db3"_s} + bundles::extensions + pictureimport::extensions();
    c.many = true;
    desktop::choose(c, [this](const QStringList &l) { add(l); });
}
void FilesModel::chooseFolder()
{
    desktop::Choice c;
    c.title = u"Choose a folder with files to import"_s;
    c.folder = true;
    desktop::choose(c, [this](const QStringList &l) { add(l); });
}
void FilesModel::drop(const QList<QUrl> &urls) { QStringList l; for (const auto &u : urls) if (u.isLocalFile()) l.append(u.toLocalFile()); add(l); }
void FilesModel::add(const QStringList &paths, std::function<void()> then)
{
    if (paths.isEmpty()) return;
    pages->job(u"files"_s)->close();
    struct Found { QList<RowList::Row> rows; QList<int> kinds; };
    // Folders may be large, and an archive has to be opened to know what it is.
    work::run(this, {}, [paths] {
        Found f;
        for (const auto &p : fileimport::expand(paths)) {
            const auto k = fileimport::kind(p);
            using K = fileimport::Kind;
            f.rows.append({medialink::key(p), {QFileInfo(p).fileName(), p, fileimport::title(k), fileimport::symbol(k), k == K::Other || k == K::Media || k == K::Backup}});
            f.kinds.append(int(k));
        }
        return f;
    }, [this, then](const Found &f) {
        auto rows = list.rows();
        for (qsizetype i = 0; i < f.rows.size(); ++i) if (!kindOf.contains(f.rows[i].key)) { rows.append(f.rows[i]); kindOf.insert(f.rows[i].key, f.kinds[i]); }
        take(rows);
        if (then) then();
    });
}
void FilesModel::take(const QList<RowList::Row> &rows)
{
    list.setRows(rows);
    QHash<QString, int> left;
    kinds.clear();
    for (const auto &r : rows) { const int k = kindOf.value(r.key); left.insert(r.key, k); kinds.insert(k); }
    kindOf = left;
    emit changed();
}
void FilesModel::remove(const QString &key) { auto l = list.rows(); l.removeIf([&](const RowList::Row &r) { return r.key == key; }); take(l); }
void FilesModel::clear() { take({}); }
QStringList FilesModel::paths() const { QStringList l; for (const auto &r : list.rows()) l.append(r.values[1].toString()); return l; }
void FilesModel::start()
{
    auto &m = pages->model;
    const auto &s = m.options();
    fileimport::Options o;
    o.library = m.library(); o.lyrics = s.lyrics; o.theme = s.lyricTheme; o.powerPoint = s.powerPoint; o.fills = s.fillsPictures; o.policy = s.filePolicy;
    if (o.lyrics.pairing == LyricOptions::Pairing::Separate) o.lyrics.pairing = LyricOptions::Pairing::Alphabet; // a file holds one text
    pages->job(u"files"_s)->run(u"Reading"_s, [l = paths(), o, c = m.context, shelf = &m.shelf](const ProgressReport &p, const StopSign &sign) -> std::optional<Report> { return fileimport::run(l, o, c, shelf, sign, p); },
                                [this](const Report &r) { if (!r.cancelled) clear(); });
}

// MARK: Export

ExportModel::ExportModel(PagesModel *p) : pages(p)
{
    connect(&p->model.ws().playlists, &StoreBase::changed, this, &ExportModel::changed);
    connect(&p->model.ws(), &Workspace::librariesChanged, this, [this] { if (pages->page() == u"export") appear(); });
}
void ExportModel::appear()
{
    const auto &ws = pages->model.ws();
    all.clear();
    for (const auto &l : ws.libraries()) if (const auto s = ws.presentations(l); !s.isEmpty()) all.append({l.name, s});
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

// MARK: Missing media

void MediaModel::appear() { const auto *j = pages->job(u"media"_s); if (!scan && !j->isRunning() && !j->hasReport()) scanNow(); }
void MediaModel::drop() { scan.reset(); matches.clear(); map.clear(); searched = 0; show(); }
void MediaModel::scanNow()
{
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
            for (const auto &x : found.mid(0, 20)) l.append(QVariantMap{{u"title"_s, nameOf(x.quality) + u": "_s + shown(x.path)}, {u"path"_s, x.path}});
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

// MARK: Backups

BackupModel::BackupModel(PagesModel *p) : pages(p) { connect(&p->keeper, &BackupKeeper::changed, this, &BackupModel::show); }
void BackupModel::appear() { work::run(this, {}, [k = &pages->keeper] { k->refresh(); return 0; }, [this](int) { show(); }); }
std::optional<BackupFile> BackupModel::file(const QString &p) const
{
    if (other && other->path == p) return other;
    for (const auto &b : pages->keeper.files()) if (b.path == p) return b;
    return {};
}
void BackupModel::show()
{
    QList<RowList::Row> rows;
    const auto add = [&](const BackupFile &b, const QString &kind, bool foreign) {
        const auto d = b.created().toLocalTime();
        rows.append({b.path, {QLocale(QLocale::English).toString(d, u"d MMM yyyy 'at' "_s) + QLocale().toString(d.time(), QLocale::ShortFormat), kind, byteSize(b.bytes), foreign}});
    };
    const auto known = pages->keeper.files();
    if (other && !known.contains(*other)) add(*other, isFolder ? u"From a folder"_s : u"From a file"_s, true);
    for (const auto &b : known) add(b, title(b.manifest.kind), false);
    list.setRows(rows);
    if (list.indexOf(path) < 0) { path.clear(); select(list.keyAt(0)); }
    emit changed();
}
void BackupModel::select(const QString &p) { if (p == path && (result || p.isEmpty())) return; path = p; compare(); }
void BackupModel::compare()
{
    result.reset(); chosen.clear(); problem.clear();
    const int mine = ++round;
    emit changed();
    const auto b = file(path);
    if (!b) return;
    work::run(this, {}, [b = *b, root = pages->model.ws().root] { return backups::compare(b, root); }, [this, mine](const QList<backups::Part> &l) {
        if (mine != round) return;
        result = l;
        for (const auto &p : l) if (p.differs()) chosen.insert(p.id);
        emit changed();
    }, [this, mine](const QString &why) { if (mine != round) return; problem = why; emit changed(); });
}
QVariantList BackupModel::parts() const
{
    QVariantList l;
    if (result) for (const auto &p : *result) if (p.differs()) {
        QStringList words;
        if (p.id.startsWith(u"Settings/")) words.append(p.missing.isEmpty() ? u"differs"_s : u"missing now"_s);
        else { if (!p.missing.isEmpty()) words.append(counted(p.missing.size()) + u" missing now"_s); if (!p.changed.isEmpty()) words.append(counted(p.changed.size()) + u" changed"_s); }
        l.append(QVariantMap{{u"id"_s, p.id}, {u"title"_s, p.title}, {u"symbol"_s, p.symbol}, {u"detail"_s, words.join(u", "_s)}, {u"names"_s, (p.missing.mid(0, 15) + p.changed.mid(0, 15)).join(u'\n')}});
    }
    return l;
}
QString BackupModel::same() const
{
    QStringList l;
    if (result) for (const auto &p : *result) if (!p.differs()) l.append(p.title.toLower());
    return l.isEmpty() ? QString() : u"The same as now: "_s + l.join(u", "_s);
}
void BackupModel::toggle(const QString &id) { if (!chosen.remove(id)) chosen.insert(id); emit changed(); }
void BackupModel::makeNow()
{
    pages->job(u"backups"_s)->run(u"Saving everything"_s, [k = &pages->keeper](const ProgressReport &p, const StopSign &sign) -> std::optional<Report> {
        Report r(u"Backup"_s);
        try {
            const auto b = k->make(BackupManifest::Kind::Manual, sign, p);
            r.add(Level::Done, QFileInfo(b.path).fileName(), plural(b.manifest.presentations, "presentation") + u", "_s + byteSize(b.bytes) + u'.');
            r.location = b.path;
        } catch (const Stopped &) { return {}; } catch (const Failure &e) { r.add(Level::Failed, u"The backup was not made"_s, e.text()); }
        return r;
    });
}
void BackupModel::take(const BackupFile &b, bool folder) { other = b; isFolder = folder; path = b.path; show(); compare(); }
void BackupModel::openFile()
{
    desktop::Choice c;
    c.title = u"Choose an Amvon backup"_s; c.kinds = u"Backups"_s; c.endings = {backups::extension};
    desktop::choose(c, [this](const QStringList &l) {
        work::run(this, {}, [p = l.value(0)] { return backups::open(p); }, [this](const BackupFile &b) { take(b, false); },
                  [this, p = l.value(0)](const QString &why) { Report r(u"Backup"_s); r.add(Level::Failed, QFileInfo(p).fileName(), why); pages->job(u"backups"_s)->setReport(r); });
    });
}
void BackupModel::openFolder()
{
    desktop::Choice c;
    c.title = u"Choose an Amvon folder copied from another computer: it holds Libraries and Settings"_s; c.folder = true;
    desktop::choose(c, [this](const QStringList &l) {
        packed = std::make_unique<QTemporaryDir>();
        pages->job(u"backups"_s)->run(u"Reading the folder"_s, [this, from = l.value(0), to = packed->path()](const ProgressReport &p, const StopSign &sign) -> std::optional<Report> {
            try {
                const auto b = backups::fromWorkspace(from, to, sign, [&p](const Progress &x) { p({u"Reading the folder"_s, x.done, x.total}); });
                work::onMain([&] { take(b, true); });
                return {};
            } catch (const Stopped &) { return {}; }
            catch (const Failure &e) { Report r(u"Folder"_s); r.add(Level::Failed, QFileInfo(from).fileName(), e.text()); return r; }
        });
    });
}
void BackupModel::restore()
{
    const auto b = file(path);
    if (!b || chosen.isEmpty()) return;
    pages->job(u"backups"_s)->run(u"Restoring"_s, [b = *b, parts = chosen, k = &pages->keeper](const ProgressReport &p, const StopSign &sign) -> std::optional<Report> { return k->restore(b, parts, sign, p); }, [this](const Report &) { compare(); });
}
void BackupModel::remove(const QString &p) { pages->keeper.remove(p); }
void BackupModel::reveal(const QString &p) { desktop::reveal({p.isEmpty() ? pages->keeper.folder() : p}); }

// MARK: The window

static PagesModel *onePages = nullptr;
static const char *const ids[] = {"propresenter", "text", "files", "export", "media", "backups"};

PagesModel::PagesModel(InterchangeModel *m) : model(*m), keeper(m->context, &m->settings), source(this), draft(this), files(this), exports(this), media(this), backups(this)
{
    onePages = this;
    for (const char *i : ids) jobs.insert(QLatin1String(i), new Job(this));
    connect(m, &InterchangeModel::optionsChanged, &draft, [this] { if (!draft.text.isEmpty()) emit draft.changed(); });
    connect(m, &InterchangeModel::themesChanged, &draft, [this] { if (!draft.text.isEmpty()) emit draft.changed(); });
    if (const QString p = launch::option("--page"); jobs.contains(p)) id = p;
}
PagesModel::~PagesModel() { if (onePages == this) onePages = nullptr; }
PagesModel *PagesModel::create(QQmlEngine *, QJSEngine *) { QQmlEngine::setObjectOwnership(onePages, QQmlEngine::CppOwnership); return onePages; }
Job *PagesModel::job(const QString &page) { auto *j = jobs.value(page); QQmlEngine::setObjectOwnership(j, QQmlEngine::CppOwnership); return j; }
void PagesModel::setPage(const QString &v) { if (v == id || !jobs.contains(v)) return; id = v; emit pageChanged(); }
void PagesModel::open(const QString &p) { setPage(p); model.context->ui()->openWindow(QLatin1String(window)); }
QVariantList PagesModel::pages() const
{
    const auto p = [](const char *id, const QString &title, const QString &symbol) { return QVariantMap{{u"id"_s, QLatin1String(id)}, {u"title"_s, title}, {u"symbol"_s, symbol}}; };
    return {p(ids[0], u"From ProPresenter"_s, u"tray.and.arrow.down"_s), p(ids[1], u"Paste text"_s, u"text.badge.plus"_s), p(ids[2], u"Files"_s, u"folder"_s),
            p(ids[3], u"Export"_s, u"square.and.arrow.up"_s), p(ids[4], u"Missing media"_s, u"photo.badge.exclamationmark"_s), p(ids[5], u"Backups"_s, u"clock.arrow.circlepath"_s)};
}
QVariantList PagesModel::policies() const
{
    QVariantList l;
    for (const auto p : {ConflictPolicy::Skip, ConflictPolicy::Replace, ConflictPolicy::KeepBoth}) l.append(QVariantMap{{u"value"_s, int(p)}, {u"id"_s, json::write(p).toString()}, {u"title"_s, title(p)}});
    return l;
}
/// {id, title, help} of choices that are stored by name.
static QVariantMap choice(const QString &id, const QString &title, const QString &help = {}) { return {{u"id"_s, id}, {u"value"_s, id}, {u"title"_s, title}, {u"help"_s, help}}; }
QVariantList PagesModel::pairings() const
{
    using P = LyricOptions::Pairing;
    QVariantList l;
    for (const auto p : {P::Alphabet, P::Lines, P::Blocks, P::Separate}) l.append(choice(json::write(p).toString(), title(p), help(p)));
    return l;
}
QVariantList PagesModel::slideModes() const
{
    return {choice(u"layout"_s, u"Keep the layout"_s, u"Texts and pictures stay where they are on the slide."_s), choice(u"text"_s, u"Text only"_s, u"The words go into one text box per slide, in the style you choose."_s)};
}
QVariantList PagesModel::schedules() const
{
    using S = InterchangeSettings::Schedule;
    QVariantList l;
    for (const auto s : {S::Off, S::Hourly, S::Daily, S::Weekly}) l.append(choice(json::write(s).toString(), title(s)));
    return l;
}
QString PagesModel::folderTitle(const QString &path) const { return path.isEmpty() ? u"Inside the workspace"_s : shown(path); }
void PagesModel::chooseBackupFolder()
{
    desktop::Choice c;
    c.title = u"Choose a folder for backups, best on another disk"_s; c.folder = true;
    desktop::choose(c, [this](const QStringList &l) { model.change([&](InterchangeSettings &s) { s.backupFolder = l.value(0); }); });
}

} // namespace amvon
