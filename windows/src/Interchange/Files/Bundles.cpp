#include "Bundles.h"
#include "Core/Documents.h"
#include "Documents.h"
#include "Interchange/Media/MediaLink.h"
#include "Interchange/ProPresenter/Config.h"
#include "Interchange/Zip.h"
#include "Interchange/Report.h"
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QSet>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace amvon {

using Level = Report::Level;

QByteArray BundleManifest::encoded() const { return QJsonDocument(json::write(*this).toObject()).toJson(QJsonDocument::Indented); }

BundleSource::BundleSource(const QString &name, const QStringList &chosen, const std::optional<Playlist> &list, const QStringList &themes, const Workspace &ws)
    : name(name), playlist(list), themes(themes), macros(ws.macros.items()), timers(ws.timers.items()), props(ws.props.items()), clearGroups(ws.clearGroups.items()), mediaFolder(ws.mediaPath()), themesFolder(ws.themesPath())
{
    QStringList all = chosen;
    if (list) for (const auto &i : list->items) if (i.content.kind == PlaylistItem::Content::Kind::Presentation) all.append(ws.locate(i.content.path));
    QSet<QString> seen;
    for (const auto &p : all) {
        const QString path = files::standard(p);
        if (const QString k = medialink::key(path); !seen.contains(k)) { seen.insert(k); songs.append({path, QFileInfo(QFileInfo(path).path()).fileName()}); }
    }
}

static QString titleOf(const QString &path) { return QFileInfo(path).completeBaseName(); }

namespace {
/// Collects what goes into a bundle under names that do not clash.
struct Packer {
    const BundleSource &s;
    BundleManifest m;
    struct Waiting { QString file, path; };
    QList<Waiting> queue;
    QSet<QString> used, missing;
    QHash<QString, QString> media, packed;

    QString unique(const QString &folder, const QString &file)
    {
        const QFileInfo i(files::safeName(file));
        const QString stem = folder + u'/' + i.completeBaseName(), ending = i.suffix().isEmpty() ? QString() : u'.' + i.suffix();
        QString p = stem + ending;
        for (int n = 2; used.contains(medialink::key(p)); ++n) p = stem + u' ' + QString::number(n) + ending;
        used.insert(medialink::key(p));
        return p;
    }
    /// The path inside the bundle, or nothing if the file cannot be found.
    std::optional<QString> add(const MediaReference &r)
    {
        const QString address = QString::fromLatin1(r.url.toEncoded());
        if (const auto i = media.constFind(address); i != media.constEnd()) return *i;
        if (!r.url.isLocalFile()) return std::nullopt;
        const QString file = medialink::resolve(QUrl::fromLocalFile(medialink::here(r)), s.mediaFolder);
        if (file.isEmpty()) { missing.insert(r.name()); return std::nullopt; }
        const QString real = medialink::key(file);
        QString p = packed.value(real);
        if (p.isEmpty()) { p = unique(u"Media"_s, QFileInfo(file).fileName()); packed.insert(real, p); queue.append({file, p}); }
        m.media.append({p, address, QFileInfo(file).size()});
        media.insert(address, p);
        return p;
    }
    std::optional<QString> add(const QString &path) { MediaReference r; r.url = QUrl::fromLocalFile(path); return add(r); }
};
template<class T> void take(const QList<T> &all, const QUuid &id, QList<T> &to)
{
    for (const auto &x : to) if (x.id == id) return;
    for (const auto &x : all) if (x.id == id) { to.append(x); return; }
}
}

Report bundles::write(const BundleSource &s, const QString &path, const StopSign &sign, const ProgressReport &progress)
{
    using C = PlaylistItem::Content;
    Report report(u"Export “"_s + s.name + u"”"_s);
    Packer k{s, {}, {}, {}, {}, {}, {}};
    auto &m = k.m;
    m.name = s.name;
    m.created = QDateTime::currentDateTimeUtc().toString(u"yyyy-MM-ddTHH:mm:ss"_s) + u'Z';
    ZipWriter zip(path);
    QHash<QString, QString> songs;
    propresenter::MacroUses uses;
    for (qsizetype i = 0; i < s.songs.size(); ++i) {
        sign.check();
        tell(progress, u"Collecting presentations"_s, i, s.songs.size());
        const auto &x = s.songs[i];
        const auto d = files::read(x.path);
        const auto p = d ? ProPresentation::parse(*d) : std::nullopt;
        if (!p) { report.add(Level::Failed, titleOf(x.path), u"The file is missing or damaged, so it is not in the bundle."_s); continue; }
        const QString place = k.unique(u"Presentations/"_s + files::safeName(x.library), QFileInfo(x.path).fileName());
        zip.add(*d, place);
        m.presentations.append({place, x.library});
        songs.insert(medialink::key(x.path), place);
        for (const auto &r : medialink::references(*p)) if (r.kind != MediaKind::Other) k.add(r);
        propresenter::macroUses(*p, uses);
    }
    if (s.playlist) {
        Playlist p = *s.playlist;
        for (auto &i : p.items) {
            const QString name = QFileInfo(i.content.path).fileName();
            if (i.content.kind == C::Kind::Presentation) {
                QString place = songs.value(medialink::key(i.content.path));
                // The list may know the file by its path on another computer.
                if (place.isEmpty()) for (auto x = songs.cbegin(); x != songs.cend(); ++x) if (medialink::key(x.key()).section(u'/', -2) == medialink::key(i.content.path).section(u'/', -2)) place = x.value();
                i.content.path = place.isEmpty() ? name : place;
            } else if (i.content.kind == C::Kind::Media) i.content.path = k.add(i.content.path).value_or(name);
        }
        m.playlists = {p};
    }
    // Macros the slides call, and whatever those macros use.
    QStringList wanted = uses.keys();
    QSet<QString> taken;
    while (!wanted.isEmpty()) {
        const QString id = wanted.takeLast();
        if (taken.contains(id)) continue;
        taken.insert(id);
        for (MacroSpec x : s.macros) {
            if (x.id.toUpper() != id) continue;
            for (auto &c : x.commands) {
                using K = Command::Kind;
                if (c.kind == K::Macro) wanted.append(c.text.toUpper());
                else if (c.kind == K::Timer || c.kind == K::ShowTimer || c.kind == K::AdjustTimer) take(s.timers, c.id, m.timers);
                else if (c.kind == K::Prop) take(s.props, c.id, m.props);
                else if (c.kind == K::ClearGroup) take(s.clearGroups, c.id, m.clearGroups);
                else if ((c.kind == K::Media || c.kind == K::Audio) && c.item) { MediaItem i = *c.item; i.path = k.add(i.path).value_or(i.path); c.item = i; }
            }
            m.macros.append(x);
            break;
        }
    }
    for (const auto &p : m.props) if (const auto w = WireMessage::parse(p.slide)) for (const auto &r : medialink::references(*w)) k.add(r);
    for (const auto &t : s.themes) {
        const QDir folder(s.themesFolder + u'/' + t);
        if (!folder.exists()) continue;
        filesBelow(folder.path(), [&](const QFileInfo &f) { zip.addFile(f.filePath(), u"Themes/"_s + t + u'/' + folder.relativeFilePath(f.filePath()), sign); return true; });
        m.themes.append(t);
    }
    for (qsizetype i = 0; i < k.queue.size(); ++i) { sign.check(); tell(progress, u"Packing media"_s, i, k.queue.size()); zip.addFile(k.queue[i].file, k.queue[i].path, sign); }
    if (m.presentations.isEmpty() && k.queue.isEmpty()) throw Failure(Failure::Kind::Empty, s.name);
    zip.add(m.encoded(), u"manifest.json"_s);
    tell(progress, u"Finishing"_s);
    zip.finish();
    QStringList done{plural(m.presentations.size(), "presentation"), plural(k.queue.size(), "media file")};
    if (!m.macros.isEmpty()) done.append(plural(m.macros.size(), "macro"));
    if (!m.themes.isEmpty()) done.append(plural(m.themes.size(), "theme"));
    report.add(Level::Done, done.join(u", "_s));
    if (!k.missing.isEmpty()) { auto l = QStringList(k.missing.cbegin(), k.missing.cend()); std::sort(l.begin(), l.end()); report.add(Level::Note, plural(l.size(), "media file") + u" not found on this computer and left out"_s, l.join(u", "_s)); }
    report.location = path;
    return report;
}

// MARK: Reading

static QString fileOf(const QString &n) { return files::safeName(QString(n).replace(u'\\', u'/').section(u'/', -1)); }
static bool isJunk(const QString &n) { return n.startsWith(u"__MACOSX") || n.section(u'/', -1).startsWith(u"._"); }
static bool isMedia(const ZipEntry &e) { return !e.isLink && !e.isDirectory() && !isJunk(e.name) && mediaKind(QFileInfo(e.name).suffix()) != MediaKind::Other; }

static bundles::Contents listed(const ZipReader &zip, const QString &path)
{
    bundles::Contents c;
    c.name = titleOf(path);
    for (const auto &e : zip.entries()) c.bytes += e.size;
    if (zip.entry(u"manifest.json"_s)) {
        zip.checkPaths();
        BundleManifest m;
        const auto o = QJsonDocument::fromJson(zip.data(u"manifest.json"_s)).object();
        if (o[u"format"_s].toString() != BundleManifest::kind()) throw Failure(Failure::Kind::NotAnArchive);
        if (o[u"version"_s].toInteger() > BundleManifest::current) throw Failure(Failure::Kind::Newer, QFileInfo(path).fileName());
        if (!json::read(QJsonValue(o), m)) throw Failure(Failure::Kind::NotAnArchive);
        for (const auto &p : m.presentations) if (!zip.entry(p.path)) throw Failure(Failure::Kind::ArchiveMissing, p.path);
        QSet<QString> media;
        for (const auto &p : m.media) { if (!zip.entry(p.path)) throw Failure(Failure::Kind::ArchiveMissing, p.path); media.insert(p.path); }
        for (const auto &t : m.themes) if (ZipReader::safePath(t) != t) throw Failure(Failure::Kind::UnsafePath, t);
        c.name = m.name;
        for (const auto &p : m.playlists) c.playlists.append(p.name);
        c.themes = m.themes;
        c.macros = int(m.macros.size());
        c.media = int(media.size());
        for (const auto &p : m.presentations) c.songs.append({p.path, titleOf(fileOf(p.path)), p.library});
        c.manifest = m;
    } else {
        // Made elsewhere: only file names are used, never the paths stored in the archive.
        for (const auto &e : zip.entries()) {
            if (!e.isLink && !isJunk(e.name) && e.name.endsWith(u".pro", Qt::CaseInsensitive)) c.songs.append({e.name, titleOf(fileOf(e.name)), c.name});
            c.media += isMedia(e);
        }
        if (zip.entry(u"data"_s)) try { for (const auto &p : propresenter::playlists(zip.data(u"data"_s)).items) c.playlists.append(p.name); } catch (const Failure &) {}
    }
    if (c.songs.isEmpty() && c.media == 0) throw Failure(Failure::Kind::Empty, QFileInfo(path).fileName());
    return c;
}
bundles::Contents bundles::contents(const QString &path) { return listed(ZipReader(path), path); }

static void importTheme(const QString &name, const ZipReader &zip, const Workspace &ws, ConflictPolicy policy, const StopSign &sign, Report &report)
{
    const QString prefix = u"Themes/"_s + name + u'/', folder = ws.themesPath() + u'/' + name, title = u"Theme “"_s + name + u"”"_s;
    try {
        if (!zip.entry(prefix + u"Theme"_s)) throw Failure(Failure::Kind::ArchiveMissing, name);
        const auto data = zip.data(prefix + u"Theme"_s);
        if (!ProTheme::parse(data)) throw Failure(Failure::Kind::ArchiveDamaged, name);
        if (const auto now = files::read(folder + u"/Theme"_s)) {
            if (*now == data) { report.add(Level::Done, title + u" is already here"_s); return; }
            if (policy != ConflictPolicy::Replace) { report.add(Level::Skipped, title + u" differs in Amvon"_s); return; }
            const QString old = ws.backupsPath() + u"/Themes"_s;
            QDir().mkpath(old);
            if (!safecopy::move(folder, files::freePath(old, QFileInfo(folder).fileName() + u' ' + safecopy::stamp(), QString()))) throw Failure(Failure::Kind::Disk, u"The theme in Amvon is in use."_s);
        }
        for (const auto &e : zip.entries()) if (e.name.startsWith(prefix) && !e.isDirectory()) zip.extract(e, ZipReader::place(folder, e.name.mid(prefix.size())), sign);
        report.add(Level::Done, title + u" added"_s);
    } catch (const Failure &e) { report.add(Level::Failed, title, e.text()); }
}
static void addPlaylist(const Playlist &p, Workspace &ws, ConflictPolicy policy, Report &report)
{
    const QString title = u"Playlist “"_s + p.name + u"”"_s;
    const auto *now = ws.playlists.find(p.id);
    if (!now) { ws.playlists.edit([&](auto &l) { l.append(p); }); report.add(Level::Done, title + u" added"_s); }
    else if (*now == p) { report.add(Level::Done, title + u" is already here"_s); return; }
    else if (policy == ConflictPolicy::Skip) { report.add(Level::Skipped, title + u" differs in Amvon"_s); return; }
    else if (policy == ConflictPolicy::Replace) { ws.playlists.editItem(p.id, [&](Playlist &x) { x = p; }); report.add(Level::Done, title + u" replaced"_s); }
    else {
        Playlist c = p;
        c.id = QUuid::createUuid();
        const auto &l = ws.playlists.items();
        for (int n = 2;; ++n) { c.name = p.name + u' ' + QString::number(n); if (std::none_of(l.cbegin(), l.cend(), [&](const Playlist &x) { return x.name == c.name; })) break; }
        ws.playlists.edit([&](auto &x) { x.append(c); });
        report.add(Level::Done, u"Playlist “"_s + c.name + u"” added"_s);
    }
    ws.playlists.save();
}

Report bundles::read(const QString &path, const std::optional<QString> &library, ConflictPolicy policy, AppContext *context, const StopSign &sign, const ProgressReport &progress)
{
    Workspace &ws = *context->workspace();
    const ZipReader zip(path);
    const auto c = listed(zip, path);
    const auto &m = c.manifest;
    Report report(u"Import “"_s + c.name + u"”"_s);
    const QTemporaryDir temp;
    if (!temp.isValid()) throw Failure(Failure::Kind::Disk, temp.errorString());
    work::onMain([&] { context->documents()->saveAll(); });

    // Media first, so presentations can point at it. A file already here with the same content is used again.
    QHash<QString, QString> byOriginal, byName, byPath;
    QHash<QString, qint64> sizes;
    int reused = 0;
    QStringList media;
    if (m) { for (const auto &x : m->media) if (!media.contains(x.path)) media.append(x.path); media.sort(); }
    else for (const auto &e : zip.entries()) if (isMedia(e)) media.append(e.name);
    qint64 needed = 0;
    for (const auto &f : media) if (const auto *e = zip.entry(f)) needed += e->size;
    if (const qint64 free = QStorageInfo(ws.root).bytesAvailable(); free > 0 && needed > free - (qint64(500) << 20)) throw Failure(Failure::Kind::NoSpace);
    const auto nameKey = [](const QString &n) { return n.normalized(QString::NormalizationForm_C).toCaseFolded(); };
    for (qsizetype i = 0; i < media.size(); ++i) {
        sign.check();
        tell(progress, u"Unpacking media"_s, i, media.size());
        const auto *e = zip.entry(media[i]);
        if (!e) continue;
        const QString name = fileOf(media[i]), t = temp.path() + u'/' + QString::number(i) + u'-' + name;
        try {
            zip.extract(*e, t, sign);
            const auto r = safecopy::copy(t, ws.mediaPath(), name, ConflictPolicy::KeepBoth, ws.backupsPath());
            reused += r.outcome == safecopy::Outcome::Identical;
            byPath.insert(media[i], r.path);
            byName.insert(nameKey(name), r.path);
        } catch (const Failure &x) { report.add(Level::Failed, name, x.text()); }
        QFile::remove(t);
    }
    if (m) for (const auto &x : m->media) { const QString k = QUrl(x.original).toString(); if (byPath.contains(x.path)) byOriginal.insert(k, byPath.value(x.path)); sizes.insert(k, x.bytes); }
    /// On the computer the bundle came from, the original files are still there and stay in use.
    const medialink::Target target = [&](const MediaReference &r) -> std::optional<QUrl> {
        const QString k = r.url.toString();
        const QFileInfo own(r.path());
        if (own.isFile() && (!sizes.contains(k) || sizes.value(k) == own.size())) return std::nullopt;
        const QString to = m ? byOriginal.value(k) : byName.value(nameKey(r.name()));
        return to.isEmpty() ? std::nullopt : std::optional(QUrl::fromLocalFile(to));
    };
    if (!media.isEmpty()) report.add(Level::Done, u"Media files: "_s + tally({{int(byPath.size()) - reused, u"copied"_s}, {reused, u"already here"_s}}));

    for (const auto &t : c.themes) importTheme(t, zip, ws, policy, sign, report);

    QHash<QString, QString> songs;
    int copied = 0, replaced = 0, same = 0;
    QStringList kept;
    for (qsizetype i = 0; i < c.songs.size(); ++i) {
        sign.check();
        tell(progress, u"Copying presentations"_s, i, c.songs.size());
        const auto &s = c.songs[i];
        try {
            const auto data = zip.data(s.entry);
            const QString folder = temp.path() + u"/song "_s + QString::number(i), t = folder + u'/' + fileOf(s.entry);
            QDir().mkpath(folder);
            writeFile(t, data);
            const auto p = ProPresentation::parse(data);
            if (!p) throw Failure(Failure::Kind::ArchiveDamaged, s.title);
            const auto links = medialink::references(*p);
            if (std::any_of(links.cbegin(), links.cend(), [&](const MediaReference &r) { return target(r).has_value(); })) work::onMain([&] {
                QString error;
                const std::unique_ptr<PresentationDocument> d(PresentationDocument::open(t, temp.path() + u"/Backups"_s, nullptr, &error));
                if (!d) throw Failure(Failure::Kind::Disk, error);
                d->edit(u"Relink media"_s, [&](ProPresentation &x) { medialink::replace(x, target); });
                if (!d->save()) throw Failure(Failure::Kind::Disk, d->error());
            });
            // A folder with a point in front is hidden, and its songs would seem lost.
            QString shelf = files::safeName(library.value_or(s.library));
            while (shelf.startsWith(u'.')) shelf.remove(0, 1);
            const auto r = safecopy::copy(t, ws.librariesPath() + u'/' + files::safeName(shelf), {}, policy, ws.backupsPath());
            songs.insert(s.entry, r.path);
            switch (r.outcome) {
            case safecopy::Outcome::Copied: ++copied; break;
            case safecopy::Outcome::Identical: ++same; break;
            case safecopy::Outcome::Kept: kept.append(s.title); break;
            case safecopy::Outcome::Replaced: ++replaced; work::onMain([&] { if (auto *d = context->documents()->opened(r.path)) d->reloadFromDisk(); }); break;
            }
        } catch (const Failure &x) { report.add(Level::Failed, s.title, x.text()); }
    }
    report.add(Level::Done, u"Presentations: "_s + tally({{copied, u"copied"_s}, {replaced, u"replaced"_s}, {same, u"already here"_s}}));
    if (!kept.isEmpty()) report.add(Level::Skipped, plural(kept.size(), "presentation") + u" that differ in Amvon"_s, kept.join(u", "_s));

    work::onMain([&] {
        using K = PlaylistItem::Content::Kind;
        ws.reloadLibraries();
        if (m) {
            auto adopt = [&](const auto &items, auto &store, const QString &word) {
                if (items.isEmpty()) return;
                auto fresh = items;
                fresh.removeIf([&](const auto &x) { for (const auto &y : store.items()) if (y.id == x.id) return true; return false; });
                store.edit([&](auto &l) { l += fresh; });
                store.save();
                report.add(Level::Done, word + u": "_s + tally({{int(fresh.size()), u"added"_s}, {int(items.size() - fresh.size()), u"already here"_s}}));
            };
            adopt(m->timers, ws.timers, u"Timers"_s);
            adopt(m->clearGroups, ws.clearGroups, u"Clear actions in slides"_s);
            auto props = m->props;
            for (auto &p : props) if (auto w = WireMessage::parse(p.slide)) if (medialink::replace(*w, target) > 0) p.slide = w->encoded();
            adopt(props, ws.props, u"Props"_s);
            auto macros = m->macros;
            for (auto &x : macros) for (auto &q : x.commands) if ((q.kind == Command::Kind::Media || q.kind == Command::Kind::Audio) && q.item) { MediaItem i = *q.item; i.path = byPath.value(i.path, i.path); q.item = i; }
            adopt(macros, ws.macros, u"Macros"_s);
            for (Playlist p : m->playlists) {
                for (auto &i : p.items) {
                    if (i.content.kind == K::Presentation) i.content.path = songs.value(i.content.path, ws.librariesPath() + u"/Default/"_s + fileOf(i.content.path));
                    else if (i.content.kind == K::Media) i.content.path = byPath.value(i.content.path, i.content.path);
                }
                addPlaylist(p, ws, policy, report);
            }
        } else if (zip.entry(u"data"_s)) {
            QList<Playlist> lists;
            try { lists = propresenter::playlists(zip.data(u"data"_s)).items; } catch (const Failure &) {}
            for (auto &p : lists) {
                p.folder.reset();
                for (auto &i : p.items) {
                    const QString name = nameKey(fileOf(i.content.path));
                    if (i.content.kind == K::Presentation) { for (auto s = songs.cbegin(); s != songs.cend(); ++s) if (nameKey(fileOf(s.key())) == name) i.content.path = s.value(); }
                    else if (i.content.kind == K::Media && byName.contains(name)) i.content.path = byName.value(name);
                }
                addPlaylist(p, ws, policy, report);
            }
        }
    });
    return report;
}

} // namespace amvon
