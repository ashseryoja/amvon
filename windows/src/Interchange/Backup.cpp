#include "Backup.h"
#include "Bible/BibleShelf.h"
#include "Core/Documents.h"
#include "Files/Documents.h"
#include "Media/MediaLink.h"
#include "Zip.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QStorageInfo>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace amvon {

using Level = Report::Level;
using Kind = BackupManifest::Kind;

QString title(Kind k)
{
    switch (k) {
    case Kind::Automatic: return u"Automatic"_s;
    case Kind::Manual: return u"Made by hand"_s;
    case Kind::BeforeRestore: return u"Before a restore"_s;
    }
    return {};
}

namespace {
/// One spelling for the names inside a backup and for those on this disk, where some letters of a Mac are not allowed.
QString placeKey(const QString &name) { return medialink::key(ZipReader::place({}, ZipReader::safePath(name))); }
QString plainKey(const QString &path) { return medialink::key(u'/' + path); }
QString first(const QString &path) { return path.section(u'/', 0, 0); }
quint32 crcOf(const QString &path)
{
    QFile f(path);
    quint32 c = 0;
    if (f.open(QIODevice::ReadOnly)) while (true) { const QByteArray d = f.read(1 << 20); if (d.isEmpty()) break; c = crc32(c, d.constData(), d.size()); }
    return c;
}
QString stemOf(const QString &path) { const auto dot = path.lastIndexOf(u'.'), slash = path.lastIndexOf(u'/'); return dot > slash + 1 ? path.left(dot) : path; }
/// Every word begins with a capital.
QString capitalised(const QString &id) { QStringList l = QString(id).replace(u'-', u' ').split(u' '); for (auto &w : l) if (!w.isEmpty()) w[0] = w[0].toUpper(); return l.join(u' '); }
}

QList<backups::Source> backups::sources(const QString &root, bool media)
{
    QList<Source> out;
    QStringList parts{u"Libraries"_s, u"Themes"_s, u"Settings"_s, u"Bibles"_s};
    if (media) parts.append(u"Media"_s);
    for (const auto &p : parts) {
        const QDir folder(root + u'/' + p);
        if (!folder.exists()) continue;
        filesBelow(folder.path(), [&](const QFileInfo &f) {
            if (!f.fileName().contains(u".unreadable-")) out.append({p + u'/' + folder.relativeFilePath(f.filePath()), f.filePath(), f.size(), f.lastModified()});
            return true;
        });
    }
    std::sort(out.begin(), out.end(), [](const Source &a, const Source &b) { return a.path < b.path; });
    return out;
}
QString backups::fingerprint(const QList<Source> &s)
{
    QCryptographicHash h(QCryptographicHash::Sha256);
    for (const auto &x : s) {
        const bool isSettings = x.path.startsWith(u"Settings/");
        h.addData((x.path + u'|' + QString::number(x.bytes) + u'|' + QString::number(isSettings ? 0 : x.changed.toMSecsSinceEpoch()) + u'\n').toUtf8());
        if (isSettings) if (const auto d = files::read(x.file)) h.addData(canonical(*d));
    }
    return QString::fromLatin1(h.result().toHex());
}
BackupFile backups::make(const QString &root, const QString &folder, Kind kind, bool media, const StopSign &sign, const ProgressReport &progress, const QString &writtenIn)
{
    const auto s = sources(root, media);
    if (s.isEmpty()) throw Failure(Failure::Kind::Empty, QFileInfo(root).fileName());
    qint64 need = 0;
    for (const auto &x : s) need += x.bytes;
    if (!QDir().mkpath(folder)) throw Failure(Failure::Kind::Disk, u"The folder “"_s + QDir::toNativeSeparators(folder) + u"” could not be made."_s);
    if (const qint64 free = QStorageInfo(folder).bytesAvailable(); free > 0 && need > free - (qint64(500) << 20)) throw Failure(Failure::Kind::NoSpace);
    const QString path = files::freePath(folder, u"Amvon "_s + safecopy::stamp(), u'.' + extension);
    BackupManifest m;
    m.kind = kind;
    m.created = QDateTime::currentDateTimeUtc().toString(u"yyyy-MM-ddTHH:mm:ss"_s) + u'Z';
    m.root = writtenIn.isEmpty() ? files::standard(root) : writtenIn;
    m.hasMedia = media;
    m.fingerprint = fingerprint(s);
    for (const auto &x : s) { m.presentations += x.path.startsWith(u"Libraries/") && x.path.endsWith(u".pro", Qt::CaseInsensitive); m.themes += x.path.startsWith(u"Themes/") && x.path.endsWith(u"/Theme"); }
    ZipWriter zip(path);
    for (qsizetype i = 0; i < s.size(); ++i) {
        sign.check();
        if (i % 10 == 0) tell(progress, u"Backing up"_s, i, s.size());
        // A song deleted at this very moment must not stop the backup of all the others.
        if (QFileInfo::exists(s[i].file)) zip.addFile(s[i].file, s[i].path, sign);
    }
    zip.add(QJsonDocument(json::write(m).toObject()).toJson(QJsonDocument::Compact), u"backup.json"_s);
    zip.finish();
    return open(path); // also proves that it can be read
}
BackupFile backups::open(const QString &path)
{
    const ZipReader zip(path);
    zip.checkPaths();
    const QString name = QFileInfo(path).fileName();
    BackupManifest m;
    const auto j = zip.entry(u"backup.json"_s) ? QJsonDocument::fromJson(zip.data(u"backup.json"_s)).object() : QJsonObject();
    if (j[u"format"_s].toString() != BackupManifest::formatName()) throw Failure(Failure::Kind::Unreadable, name);
    if (j[u"version"_s].toInteger() > BackupManifest::current) throw Failure(Failure::Kind::Newer, name);
    if (!json::read(QJsonValue(j), m)) throw Failure(Failure::Kind::Unreadable, name);
    return {files::standard(path), QFileInfo(path).size(), m};
}
QList<BackupFile> backups::list(const QString &folder)
{
    QList<BackupFile> l;
    for (const auto &f : QDir(folder).entryInfoList({u"*."_s + extension}, QDir::Files)) if (!f.fileName().startsWith(u'.')) try { l.append(open(f.filePath())); } catch (const Failure &) {}
    std::sort(l.begin(), l.end(), [](const BackupFile &a, const BackupFile &b) { return a.manifest.created != b.manifest.created ? a.manifest.created > b.manifest.created : a.path > b.path; });
    return l;
}
void backups::prune(const QString &folder, const QString &root, int keep)
{
    int automatic = 0, safety = 0;
    for (const auto &b : list(folder)) {
        if (!files::same(b.manifest.root, root)) continue;
        if ((b.manifest.kind == Kind::Automatic && ++automatic > qMax(1, keep)) || (b.manifest.kind == Kind::BeforeRestore && ++safety > 3)) QFile::remove(b.path);
    }
}

// MARK: Comparing

std::pair<QString, QString> backups::settingsTitle(const QString &id)
{
    static const QHash<QString, std::pair<QString, QString>> names{{u"playlists"_s, {u"Playlists"_s, u"list.bullet"_s}}, {u"media"_s, {u"Media bin"_s, u"photo.stack"_s}}, {u"timers"_s, {u"Timers"_s, u"timer"_s}}, {u"props"_s, {u"Props"_s, u"square.on.square"_s}}, {u"macros"_s, {u"Macros"_s, u"bolt"_s}},
        {u"masks"_s, {u"Masks"_s, u"theatermasks"_s}}, {u"external-libraries"_s, {u"Linked libraries"_s, u"externaldrive"_s}}, {u"clear-groups"_s, {u"Clear actions in slides"_s, u"xmark.circle"_s}}, {u"screens"_s, {u"Screens"_s, u"display.2"_s}}, {u"looks"_s, {u"Looks"_s, u"square.grid.3x3"_s}},
        {u"stage-layouts"_s, {u"Stage layouts"_s, u"person.wave.2"_s}}, {u"groups"_s, {u"Group names"_s, u"tag"_s}}, {u"labels"_s, {u"Slide labels"_s, u"bookmark"_s}}, {u"bibles"_s, {u"List of Bibles"_s, u"book.closed"_s}}, {u"interchange"_s, {u"Import and backup settings"_s, u"arrow.left.arrow.right"_s}},
        {u"media-rules"_s, {u"Added files"_s, u"photo.on.rectangle"_s}}};
    return names.value(id, {capitalised(id), u"gearshape"_s});
}
static QJsonValue mapped(const QJsonValue &v, const std::function<QString(const QString &)> &f)
{
    if (v.isString()) { const QString s = v.toString(); return f(s); }
    if (v.isArray()) { QJsonArray a; for (const auto &x : v.toArray()) a.append(mapped(x, f)); return a; }
    if (v.isObject()) { QJsonObject o; const auto from = v.toObject(); for (auto i = from.begin(); i != from.end(); ++i) o.insert(i.key(), mapped(i.value(), f)); return o; }
    return v;
}
static QByteArray bytes(const QJsonValue &v) { return v.isArray() ? QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact) : QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact); }
static std::optional<QJsonValue> parsed(const QByteArray &d)
{
    QJsonParseError e;
    const auto j = QJsonDocument::fromJson(d, &e);
    if (e.error != QJsonParseError::NoError) return std::nullopt;
    return j.isArray() ? QJsonValue(j.array()) : QJsonValue(j.object());
}
QByteArray backups::localised(const QByteArray &d, const QString &from, const QString &to)
{
    const auto v = from.isEmpty() || from == to ? std::nullopt : parsed(d);
    if (!v) return d;
    static const QRegularExpression absolute(u"^(/|[A-Za-z]:[/\\\\])"_s);
    const QString old = QString(from).replace(u'\\', u'/') + u'/';
    int n = 0;
    const auto out = mapped(*v, [&](const QString &s) -> QString {
        if (s.size() < 4 || !s.contains(absolute)) return s;
        const QString p = QString(s).replace(u'\\', u'/');
        if (p.startsWith(old)) { ++n; return to + u'/' + p.mid(old.size()); }
        MediaReference r;
        r.url = QUrl::fromLocalFile(p);
        const QString here = medialink::here(r);
        if (here == s || !QFileInfo::exists(here)) return s;
        ++n;
        return here;
    });
    return n ? bytes(out) : d;
}
/// One text for a value, whatever the order of its keys.
static QString oneText(const QJsonValue &v)
{
    if (v.isObject()) { QString s(u'{'); const auto o = v.toObject(); for (auto i = o.begin(); i != o.end(); ++i) s += i.key() + u':' + oneText(i.value()) + u','; return s + u'}'; }
    if (v.isArray()) { QString s(u'['); for (const auto &x : v.toArray()) s += oneText(x) + u','; return s + u']'; }
    return v.isString() ? u'"' + v.toString() + u'"' : v.isDouble() ? QString::number(v.toDouble(), 'g', 15) : v.isBool() ? (v.toBool() ? u"true"_s : u"false"_s) : u"null"_s;
}
static QJsonValue sorted(const QJsonValue &v)
{
    if (v.isObject()) { QJsonObject o; const auto from = v.toObject(); for (auto i = from.begin(); i != from.end(); ++i) o.insert(i.key(), sorted(i.value())); return o; }
    if (!v.isArray()) return v;
    QList<QJsonValue> l;
    for (const auto &x : v.toArray()) l.append(sorted(x));
    const auto isPlain = [](const QJsonValue &x) { return !x.isArray() && !x.isObject(); };
    QStringList texts;
    bool pairs = l.size() % 2 == 0;
    for (qsizetype i = 0; pairs && i < l.size(); i += 2) pairs = l[i].isString() && !l[i + 1].isString();
    if (std::all_of(l.cbegin(), l.cend(), isPlain)) for (const auto &x : l) texts.append(oneText(x));
    else if (pairs) for (qsizetype i = 0; i < l.size(); i += 2) texts.append(oneText(l[i]) + oneText(l[i + 1]));
    else { QJsonArray a; for (const auto &x : l) a.append(x); return a; }
    texts.sort();
    return QJsonArray::fromStringList(texts);
}
QByteArray backups::canonical(const QByteArray &d) { const auto v = parsed(d); return v ? oneText(sorted(*v)).toUtf8() : d; }

QList<backups::Part> backups::compare(const BackupFile &b, const QString &root)
{
    const ZipReader zip(b.path);
    zip.checkPaths();
    QHash<QString, Source> here;
    for (const auto &s : sources(root, b.manifest.hasMedia)) here.insert(plainKey(s.path), s);
    const QString now = files::standard(root);
    QList<Part> parts{{u"Libraries"_s, u"Presentations"_s, u"books.vertical"_s, {}, {}, 0, 0}, {u"Themes"_s, u"Themes"_s, u"paintpalette"_s, {}, {}, 0, 0}, {u"Bibles"_s, u"Bibles"_s, u"book.closed"_s, {}, {}, 0, 0}, {u"Media"_s, u"Media files"_s, u"photo.on.rectangle"_s, {}, {}, 0, 0}}, lists;
    const auto part = [&](const QString &id) { return std::find_if(parts.begin(), parts.end(), [&](const Part &p) { return p.id == id; }); };
    QSet<QString> seen;
    for (const auto &e : zip.entries()) {
        if (e.isDirectory() || e.name == u"backup.json") continue;
        const QString key = placeKey(e.name);
        seen.insert(key);
        const auto mine = here.constFind(key);
        if (e.name.startsWith(u"Settings/")) {
            const QString id = QFileInfo(e.name).completeBaseName();
            const auto [title, symbol] = settingsTitle(id);
            Part p{e.name, title, symbol, {}, {}, 0, 0};
            if (mine == here.constEnd()) p.missing = {title};
            else if (canonical(localised(zip.data(e), b.manifest.root, now)) == canonical(files::read(mine->file).value_or(QByteArray()))) p.same = 1;
            else p.changed = {title};
            lists.append(p);
            continue;
        }
        const auto p = part(first(e.name));
        if (p == parts.end()) continue;
        const QString name = p->id == u"Themes" ? e.name.section(u'/', 1, -2) : stemOf(e.name.section(u'/', 1));
        if (mine == here.constEnd()) { if (p->missing.isEmpty() || p->missing.last() != name) p->missing.append(name); }
        else if (mine->bytes == e.size && (mine->bytes > (qint64(64) << 20) || crcOf(mine->file) == e.crc)) ++p->same;
        else if (p->changed.isEmpty() || p->changed.last() != name) p->changed.append(name);
    }
    for (auto i = here.cbegin(); i != here.cend(); ++i) if (!seen.contains(i.key())) if (const auto p = part(first(i->path)); p != parts.end()) ++p->onlyHere;
    parts.removeIf([](const Part &p) { return !p.differs() && p.same == 0; });
    std::sort(lists.begin(), lists.end(), [](const Part &x, const Part &y) { return x.title < y.title; });
    return parts + lists;
}
bool backups::looksLikeWorkspace(const QString &folder) { return QFileInfo(folder + u"/Libraries"_s).isDir() && QFileInfo(folder + u"/Settings"_s).isDir(); }
QString backups::formerRoot(const QString &folder)
{
    const auto v = parsed(files::read(folder + u"/Settings/playlists.json"_s).value_or(QByteArray()));
    QHash<QString, int> votes;
    if (v) mapped(*v, [&](const QString &s) {
        const QString p = QString(s).replace(u'\\', u'/');
        if (const auto at = p.lastIndexOf(u"/Libraries/"); at > 0 && p.endsWith(u".pro", Qt::CaseInsensitive)) ++votes[p.left(at)];
        return s;
    });
    QString best;
    for (auto i = votes.cbegin(); i != votes.cend(); ++i) if (best.isEmpty() || i.value() > votes.value(best) || (i.value() == votes.value(best) && i.key() < best)) best = i.key();
    return best;
}

BackupFile backups::fromWorkspace(const QString &folder, const QString &temporary, const StopSign &sign, const ProgressReport &progress)
{
    // The folder may have been put into another one while it was copied.
    QStringList found;
    if (looksLikeWorkspace(folder)) found.append(folder);
    else for (const auto &f : QDir(folder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) if (looksLikeWorkspace(f.filePath())) found.append(f.filePath());
    if (found.size() != 1) throw Failure(Failure::Kind::NoWorkspace, QFileInfo(folder).fileName());
    return make(found[0], temporary, Kind::Manual, QFileInfo(found[0] + u"/Media"_s).isDir(), sign, progress, formerRoot(found[0]));
}

// MARK: The keeper

BackupKeeper::BackupKeeper(AppContext *c, Store<InterchangeSettings> *s, BibleShelf *b, QObject *parent) : QObject(parent), context(c), settings(s), shelf(b)
{
    timer.setTimerType(Qt::VeryCoarseTimer);
    connect(&timer, &QTimer::timeout, this, &BackupKeeper::tick);
}
BackupKeeper::~BackupKeeper()
{
    sign.stop();
    // Other parts of the program save their old settings once more before it ends, so the restored ones are written after them.
    for (auto i = later.cbegin(); i != later.cend(); ++i) files::write(i.key(), i.value());
}
QString BackupKeeper::folder() const { const auto &o = settings->items().first(); return o.backupFolder ? *o.backupFolder : backups::folder(context->workspace()->root); }
void BackupKeeper::start() { timer.start(60 * 1000); }
void BackupKeeper::tick()
{
    timer.start(10 * 60 * 1000);
    if (context->live()->audienceEnabled()) { timer.start(60 * 1000); return; } // nothing heavy during a show
    work::start([this, s = sign] { try { runIfDue(QDateTime::currentDateTimeUtc(), s); } catch (...) {} });
}
void BackupKeeper::refresh()
{
    const QString f = work::onMain([&] { return folder(); });
    const auto l = backups::list(f);
    work::onMain([&] { if (l != known) { known = l; emit changed(); } });
}
std::optional<BackupFile> BackupKeeper::runIfDue(const QDateTime &now, const StopSign &stop)
{
    const auto o = work::onMain([&] { return settings->items().first(); });
    const double every = interval(o.backupSchedule);
    if (every <= 0) return std::nullopt;
    refresh();
    const QString root = context->workspace()->root;
    std::optional<BackupFile> last;
    for (const auto &b : work::onMain([&] { return known; })) if (!last && b.manifest.kind != Kind::BeforeRestore && files::same(b.manifest.root, root)) last = b;
    if (last && double(last->created().secsTo(now)) < every) return std::nullopt;
    work::onMain([&] { saveEverything(); });
    if (last && last->manifest.hasMedia == o.backupIncludesMedia && backups::fingerprint(backups::sources(root, o.backupIncludesMedia)) == last->manifest.fingerprint) return std::nullopt;
    try { return make(Kind::Automatic, stop); } catch (const Failure &) { return std::nullopt; }
}
void BackupKeeper::saveEverything()
{
    context->documents()->saveAll();
    context->workspace()->flush();
    shelf->list.flush();
    settings->flush();
}
BackupFile BackupKeeper::make(Kind kind, const StopSign &stop, const ProgressReport &progress)
{
    if (!working.tryLock()) throw Failure(Failure::Kind::Disk, u"Another backup is being made at this moment."_s);
    struct Unlock { QMutex &m; ~Unlock() { m.unlock(); } } unlock{working};
    const auto [o, to] = work::onMain([&] { saveEverything(); return std::pair(settings->items().first(), folder()); });
    const QString root = context->workspace()->root;
    try {
        const auto b = backups::make(root, to, kind, kind != Kind::BeforeRestore && o.backupIncludesMedia, stop, progress);
        backups::prune(to, root, o.backupLimit);
        work::onMain([&] { problem.clear(); });
        refresh();
        return b;
    } catch (const Failure &e) { work::onMain([&] { problem = e.text(); emit changed(); }); throw; }
}
void BackupKeeper::remove(const QString &path)
{
    if (shelf->discard) shelf->discard(path); else QFile::moveToTrash(path);
    known.removeIf([&](const BackupFile &b) { return files::same(b.path, path); });
    emit changed();
}
Report BackupKeeper::restore(const BackupFile &b, const QSet<QString> &parts, const StopSign &stop, const ProgressReport &progress)
{
    Report report(u"Restore"_s);
    Workspace &ws = *context->workspace();
    try {
        tell(progress, u"Saving the present state"_s);
        const auto safety = make(Kind::BeforeRestore, stop, progress);
        report.add(Level::Note, u"The state before this restore is kept"_s, QFileInfo(safety.path).fileName());
    } catch (const Failure &e) { report.add(Level::Failed, u"The present state could not be saved, so nothing was changed"_s, e.text()); return report; }
    std::unique_ptr<ZipReader> zip;
    try { zip = std::make_unique<ZipReader>(b.path); zip->checkPaths(); } catch (const Failure &e) { report.add(Level::Failed, QFileInfo(b.path).fileName(), e.text()); return report; }
    QHash<QString, backups::Source> here;
    for (const auto &s : backups::sources(ws.root, b.manifest.hasMedia)) here.insert(plainKey(s.path), s);
    QHash<QString, int> back;
    QStringList restart;
    QList<ZipEntry> entries;
    for (const auto &e : zip->entries()) if (!e.isDirectory() && parts.contains(e.name.startsWith(u"Settings/") ? e.name : first(e.name))) entries.append(e);
    const QString root = files::standard(ws.root);
    try {
        for (qsizetype i = 0; i < entries.size(); ++i) {
            const auto &e = entries[i];
            stop.check();
            if (i % 5 == 0) tell(progress, u"Restoring"_s, i, entries.size());
            const QString target = ZipReader::place(root, ZipReader::safePath(e.name));
            const auto now = here.constFind(placeKey(e.name));
            try {
                if (e.name.startsWith(u"Settings/")) {
                    const auto d = backups::localised(zip->data(e), b.manifest.root, root);
                    const QString id = QFileInfo(e.name).completeBaseName();
                    if (!parsed(d)) throw Failure(Failure::Kind::ArchiveDamaged, QFileInfo(e.name).fileName());
                    if (work::onMain([&] { return adopt(id, d); })) { ++back[u"list"_s]; continue; }
                    writeFile(target, d);
                    work::onMain([&] { later.insert(target, d); });
                    restart.append(backups::settingsTitle(id).first);
                    continue;
                }
                if (now != here.constEnd() && now->bytes == e.size && crcOf(now->file) == e.crc) continue;
                const QString to = now != here.constEnd() ? now->file : target;
                zip->extract(e, to, stop);
                if (to.endsWith(u".pro", Qt::CaseInsensitive)) work::onMain([&] { if (auto *d = context->documents()->opened(to)) d->reloadFromDisk(); });
                ++back[first(e.name)];
            } catch (const Failure &x) { report.add(Level::Failed, e.name, x.text()); }
        }
    } catch (const Stopped &) { report.cancelled = true; }
    work::onMain([&] { ws.reloadLibraries(); });
    for (const auto &[k, word] : {std::pair(u"Libraries"_s, "presentation"), std::pair(u"Themes"_s, "theme file"), std::pair(u"Bibles"_s, "Bible"), std::pair(u"Media"_s, "media file"), std::pair(u"list"_s, "list")}) if (back.contains(k)) report.add(Level::Done, plural(back.value(k), word) + u" put back"_s);
    restart.sort();
    if (!restart.isEmpty()) report.add(Level::Note, u"Quit and open Amvon again to use the restored settings"_s, restart.join(u", "_s));
    if (back.isEmpty() && restart.isEmpty() && report.count(Level::Failed) == 0 && !report.cancelled) report.add(Level::Done, u"Everything chosen was already the same"_s);
    return report;
}
/// Lists held in memory are replaced there too. False means another part of the program owns the file and reads it at the next start.
bool BackupKeeper::adopt(const QString &id, const QByteArray &d)
{
    auto &ws = *context->workspace();
    auto put = [&]<class T>(Store<T> &s) {
        QList<T> l;
        const auto v = parsed(d);
        if (!v || !json::read(*v, l)) throw Failure(Failure::Kind::Unreadable, backups::settingsTitle(id).first);
        s.set(l);
        s.save();
        return true;
    };
    if (id == u"playlists") return put(ws.playlists);
    if (id == u"media") return put(ws.media);
    if (id == u"timers") return put(ws.timers);
    if (id == u"props") return put(ws.props);
    if (id == u"macros") return put(ws.macros);
    if (id == u"masks") return put(ws.masks);
    if (id == u"external-libraries") return put(ws.externalLibraries);
    if (id == u"clear-groups") return put(ws.clearGroups);
    if (id == u"screens") return put(ws.screens);
    if (id == u"stage-layouts") return put(ws.stageLayouts);
    if (id == u"looks") {
        put(ws.looks);
        if (!ws.looks.find(context->live()->look()) && !ws.looks.items().isEmpty()) context->live()->setLook(ws.looks.items().first().id);
        return true;
    }
    if (id == u"groups") return put(ws.groupColors);
    if (id == u"labels") return put(ws.slideLabels);
    if (id == u"bibles") return put(shelf->list);
    if (id == u"interchange") { put(*settings); if (settings->items().isEmpty()) settings->set({InterchangeSettings()}); return true; }
    if (id == u"media-rules") return put(ws.mediaRules);
    return false;
}

} // namespace amvon
