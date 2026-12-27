#include "MediaLibrary.h"
#include <QDirIterator>
#include <QRandomGenerator>
#include <algorithm>

namespace amvon {

namespace {
template<class T> void shuffle(QList<T> &l) { std::shuffle(l.begin(), l.end(), *QRandomGenerator::global()); }
const QStringList pictures = {QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("gif"), QStringLiteral("bmp"), QStringLiteral("webp"), QStringLiteral("tif"), QStringLiteral("tiff"), QStringLiteral("svg"), QStringLiteral("ico"), QStringLiteral("jfif")};
const QStringList videos = {QStringLiteral("mp4"), QStringLiteral("m4v"), QStringLiteral("mov"), QStringLiteral("mkv"), QStringLiteral("webm"), QStringLiteral("avi"), QStringLiteral("wmv"), QStringLiteral("mpg"), QStringLiteral("mpeg"), QStringLiteral("m2ts"), QStringLiteral("mts"), QStringLiteral("ts"), QStringLiteral("flv"), QStringLiteral("3gp"), QStringLiteral("ogv"), QStringLiteral("vob"), QStringLiteral("asf"), QStringLiteral("mxf")};
const QStringList sounds = {QStringLiteral("mp3"), QStringLiteral("m4a"), QStringLiteral("aac"), QStringLiteral("wav"), QStringLiteral("flac"), QStringLiteral("ogg"), QStringLiteral("oga"), QStringLiteral("opus"), QStringLiteral("wma"), QStringLiteral("aif"), QStringLiteral("aiff"), QStringLiteral("aifc"), QStringLiteral("caf"), QStringLiteral("mka"), QStringLiteral("ac3"), QStringLiteral("mp2"), QStringLiteral("m4b")};
}

QList<MediaPlaylist> MediaLibrary::playlists(bool audio) const { QList<MediaPlaylist> r; for (const auto &p : all()) if (p.isAudio == audio && !p.dj && p.id != MediaPlaylist::inputsID()) r.append(p); return r; }
QList<MediaPlaylist> MediaLibrary::djPlaylists() const { QList<MediaPlaylist> r; for (const auto &p : all()) if (p.dj) r.append(p); return r; }
QList<MediaItem> MediaLibrary::inputs() const { QList<MediaItem> r; for (const auto &p : all()) for (const auto &i : p.items) if (i.kind == MediaItem::Kind::Input) r.append(i); return r; }
const MediaItem *MediaLibrary::item(const QUuid &id) const { if (id.isNull()) return nullptr; for (const auto &p : all()) for (const auto &i : p.items) if (i.id == id) return &i; return nullptr; }
const MediaPlaylist *MediaLibrary::playlistOf(const QUuid &id) const { for (const auto &p : all()) for (const auto &i : p.items) if (i.id == id) return &p; return nullptr; }
QList<MediaItem> MediaLibrary::everything() const { QList<MediaItem> r; for (const auto &p : all()) r += p.items; return r; }

// MARK: Playlists

QString MediaLibrary::unique(const QString &n, bool audio) const
{
    QSet<QString> taken;
    for (const auto &p : all()) if (p.isAudio == audio) taken.insert(p.name);
    QString out = n;
    for (int i = 2; taken.contains(out); ++i) out = n + u' ' + QString::number(i);
    return out;
}
QUuid MediaLibrary::addPlaylist(const QString &name, bool audio, const std::optional<QString> &folder)
{
    MediaPlaylist p;
    p.name = unique(name, audio); p.isAudio = audio; p.folder = folder;
    set(all() + QList{p});
    return p.id;
}
void MediaLibrary::removePlaylist(const QUuid &id) { auto l = all(); l.removeIf([&](const auto &p) { return p.id == id; }); set(l); }
void MediaLibrary::movePlaylist(const QUuid &id, const QUuid &before)
{
    if (id == before) return;
    auto l = all();
    const auto i = context->workspace()->media.indexOf(id);
    if (i < 0) return;
    const auto p = l.takeAt(i);
    qsizetype to = l.size();
    for (qsizetype k = 0; k < l.size(); ++k) if (l[k].id == before) to = k;
    l.insert(to, p);
    set(l);
}

// MARK: Items

void MediaLibrary::change(const QSet<QUuid> &ids, const std::function<void(MediaItem &)> &f) { auto l = all(); for (auto &p : l) for (qsizetype i = 0; i < p.items.size(); ++i) if (ids.contains(p.items[i].id)) f(p.items[i]); set(l); }
void MediaLibrary::remove(const QSet<QUuid> &ids) { auto l = all(); for (auto &p : l) p.items.removeIf([&](const auto &i) { return ids.contains(i.id); }); set(l); }
void MediaLibrary::move(const QSet<QUuid> &ids, const QUuid &playlist, const QUuid &before)
{
    const auto t = context->workspace()->media.indexOf(playlist);
    if (t < 0) return;
    auto l = all();
    QList<MediaItem> moved;
    QSet<QUuid> gone;
    for (const auto &i : everything()) if (ids.contains(i.id) && (i.kind == MediaItem::Kind::Audio) == l[t].isAudio) { moved.append(i); gone.insert(i.id); }
    if (moved.isEmpty()) return;
    // If the place itself is being moved, use the next item that stays.
    QUuid anchor = before;
    if (gone.contains(before)) {
        anchor = {};
        bool passed = false;
        for (const auto &i : std::as_const(l[t].items)) { passed |= i.id == before; if (passed && !gone.contains(i.id)) { anchor = i.id; break; } }
    }
    for (auto &p : l) p.items.removeIf([&](const auto &i) { return gone.contains(i.id); });
    auto &to = l[t].items;
    qsizetype at = to.size();
    for (qsizetype k = 0; k < to.size(); ++k) if (to[k].id == anchor) at = k;
    for (const auto &i : std::as_const(moved)) to.insert(at++, i);
    set(l);
}
void MediaLibrary::duplicate(const QSet<QUuid> &ids)
{
    auto l = all();
    for (auto &p : l) for (qsizetype i = p.items.size() - 1; i >= 0; --i) if (ids.contains(p.items[i].id)) { auto c = p.items[i]; c.id = QUuid::createUuid(); c.name += QStringLiteral(" copy"); p.items.insert(i + 1, c); }
    set(l);
}
MediaItem MediaLibrary::resolved(const MediaItem &m) const
{
    if (const auto *i = item(m.id)) { auto r = *i; r.isForeground = m.isForeground; return r; }
    const QString path = catalog->path(m).value_or(m.path);
    for (const auto &p : all()) {
        if (p.dj) continue;
        for (const auto &i : p.items) if (files::same(i.path, m.path) || files::same(i.path, path)) { if (i.kind != m.kind) break; auto r = i; r.isForeground = m.isForeground; return r; }
    }
    auto out = m;
    // An unknown sound is an effect or a track that belongs to a slide: once is enough.
    if (m.kind == MediaItem::Kind::Audio && m.playback == PlaybackMode::Loop && !m.options) out.playback = PlaybackMode::Stop;
    return out;
}

// MARK: What follows

std::optional<MediaItem> MediaLibrary::next(const QUuid &id, int step)
{
    const auto *p = playlistOf(id);
    if (!p) return std::nullopt;
    QList<MediaItem> usable;
    for (const auto &i : p->items) if (i.kind != MediaItem::Kind::Input && (i.id == id || !catalog->isMissing(i))) usable.append(i);
    const auto find = [&](const QUuid &x) { for (qsizetype i = 0; i < usable.size(); ++i) if (usable[i].id == x) return i; return qsizetype(-1); };
    const bool repeats = p->repeats.value_or(false);
    if (p->shuffles.value_or(false)) {
        // Every item comes once before any comes again.
        const auto fresh = [&] { QList<QUuid> b; for (const auto &i : std::as_const(usable)) if (i.id != id) b.append(i.id); shuffle(b); return b; };
        QList<QUuid> bag = bags.contains(p->id) ? bags[p->id] : fresh();
        bag.removeIf([&](const QUuid &b) { return b == id || find(b) < 0; });
        if (bag.isEmpty() && repeats) { bag = fresh(); if (bag.isEmpty()) return usable.isEmpty() ? std::nullopt : std::optional(usable.first()); }
        if (bag.isEmpty()) { bags.remove(p->id); return std::nullopt; }
        const QUuid n = bag.takeFirst();
        bags[p->id] = bag;
        return usable[find(n)];
    }
    const auto i = find(id);
    if (i < 0) return std::nullopt;
    const auto j = i + step;
    if (j >= 0 && j < usable.size()) return usable[j];
    return repeats ? std::optional(step > 0 ? usable.first() : usable.last()) : std::nullopt;
}
QUuid MediaLibrary::addDJ(const QString &name, const DJRules &rules, bool shuffles, bool repeats, const QList<MediaItem> &items)
{
    MediaPlaylist p;
    p.name = unique(name, true); p.isAudio = true; p.dj = rules; p.items = items;
    if (shuffles) p.shuffles = true;
    if (repeats) p.repeats = true;
    set(all() + QList{p});
    return p.id;
}
std::optional<MediaItem> MediaLibrary::pick(const MediaPlaylist &p, const QUuid &last, const QSet<QUuid> &skipping, bool wraps)
{
    QList<MediaItem> usable;
    for (const auto &i : p.items) if (!skipping.contains(i.id) && !catalog->isMissing(i)) usable.append(i);
    if (usable.isEmpty()) return std::nullopt;
    if (p.shuffles.value_or(false)) {
        QList<MediaItem> left;
        for (const auto &i : std::as_const(usable)) if (!played.value(p.id).contains(i.id)) left.append(i);
        if (left.isEmpty()) { if (!wraps) return std::nullopt; played[p.id].clear(); left = usable; }
        if (left.size() > 1) left.removeIf([&](const auto &i) { return i.id == last; });
        return left[QRandomGenerator::global()->bounded(left.size())];
    }
    bool passed = false;
    for (const auto &i : p.items) {
        if (passed) { for (const auto &u : std::as_const(usable)) if (u.id == i.id) return u; }
        passed |= !last.isNull() && i.id == last;
    }
    if (!passed) return usable.first();
    return wraps ? std::optional(usable.first()) : std::nullopt;
}

// MARK: Import

std::optional<MediaItem::Kind> MediaLibrary::kind(const QString &path)
{
    const QString e = QFileInfo(path).suffix().toLower();
    if (pictures.contains(e)) return MediaItem::Kind::Image;
    if (videos.contains(e)) return MediaItem::Kind::Video;
    if (sounds.contains(e)) return MediaItem::Kind::Audio;
    return std::nullopt;
}
QString MediaLibrary::patterns(std::optional<MediaItem::Kind> k)
{
    QStringList l;
    if (!k || *k == MediaItem::Kind::Image) l += pictures;
    if (!k || *k == MediaItem::Kind::Video) l += videos;
    if (!k || *k == MediaItem::Kind::Audio) l += sounds;
    return QStringLiteral("*.") + l.join(QStringLiteral(" *."));
}
QStringList MediaLibrary::files(const QStringList &paths)
{
    QStringList r;
    for (const auto &p : paths) {
        if (!QFileInfo(p).isDir()) { r.append(p); continue; }
        QStringList in;
        QDirIterator d(p, QDir::Files, QDirIterator::Subdirectories);
        while (d.hasNext()) { const QString f = d.next(); if (kind(f) && !QFileInfo(f).fileName().startsWith(u'.')) in.append(f); }
        std::sort(in.begin(), in.end(), [](const QString &a, const QString &b) { return amvon::files::before(a, b); });
        r += in;
    }
    return r;
}
void MediaLibrary::add(const QStringList &paths, const QUuid &playlist, const QUuid &before, std::function<void(const ImportResult &)> done)
{
    // Copying takes a while, and so does looking through folders.
    const bool copies = context->workspace()->copiesMedia();
    const QString folder = context->workspace()->mediaPath();
    QThreadPool::globalInstance()->start([self = QPointer(this), paths, playlist, before, done = std::move(done), copies, folder] {
        ImportResult r;
        QList<MediaItem> p, s;
        for (const auto &f : files(paths)) {
            const auto k = kind(f);
            const QString name = QFileInfo(f).fileName();
            if (!k) { r.skipped.append(name); continue; }
            const auto at = copies || Workspace::isPassing(f) ? Workspace::copy(f, folder) : std::optional(amvon::files::standard(f));
            if (!at) { r.failed.append(name); continue; }
            (*k == MediaItem::Kind::Audio ? s : p).append(MediaItem(QFileInfo(f).completeBaseName(), *at, *k));
        }
        QMetaObject::invokeMethod(qApp, [self, p, s, playlist, before, r, done] { if (!self) return; const auto x = self->place(p, s, playlist, before, r); if (done) done(x); }, Qt::QueuedConnection);
    });
}
MediaLibrary::ImportResult MediaLibrary::place(const QList<MediaItem> &pics, const QList<MediaItem> &snds, const QUuid &playlist, const QUuid &before, ImportResult r)
{
    const auto &s = settings->value();
    for (const bool audio : {false, true}) {
        auto l = audio ? snds : pics;
        if (l.isEmpty()) continue;
        for (auto &i : l) { i.scaling = s.importScaling; i.isForeground = !audio && s.importForeground; i.playback = audio ? s.audioPlayback : s.importPlayback; }
        const auto *w = this->playlist(playlist);
        const bool wanted = w && w->isAudio == audio && w->id != MediaPlaylist::inputsID();
        if (!wanted && !playlist.isNull()) r.elsewhere += int(l.size());
        const auto lists = playlists(audio);
        const QUuid target = wanted ? playlist : !lists.isEmpty() ? lists.first().id : addPlaylist(audio ? QStringLiteral("Music") : QStringLiteral("Backgrounds"), audio);
        changePlaylist(target, [&](MediaPlaylist &p) {
            qsizetype at = p.items.size();
            if (wanted) for (qsizetype k = 0; k < p.items.size(); ++k) if (p.items[k].id == before) at = k;
            for (const auto &i : std::as_const(l)) p.items.insert(at++, i);
        });
        for (const auto &i : std::as_const(l)) r.added.append(i.id);
    }
    return r;
}

// MARK: Missing files

QList<MediaItem> MediaLibrary::missing() const { QList<MediaItem> r; for (const auto &i : everything()) if (i.kind != MediaItem::Kind::Input && !catalog->path(i)) r.append(i); return r; }
void MediaLibrary::relink(const QUuid &id, const QString &path)
{
    const auto *i = item(id);
    if (!i) return;
    const QString old = i->path;
    QSet<QUuid> ids;
    for (const auto &x : everything()) if (x.path == old) ids.insert(x.id);
    change(ids, [&](MediaItem &x) { x.path = amvon::files::standard(path); });
    catalog->refresh(everything());
}
QHash<QString, QString> MediaLibrary::matches(const QList<MediaItem> &items, const QString &folder)
{
    QHash<QString, QString> exact, loose, out;
    for (const auto &f : files({folder})) {
        const QFileInfo i(f);
        const QString a = i.fileName().toLower(), b = i.completeBaseName().toLower();
        if (!exact.contains(a)) exact.insert(a, f);
        if (!loose.contains(b)) loose.insert(b, f);
    }
    for (const auto &i : items) {
        // The path may come from another computer, with its own kind of slashes.
        const QFileInfo f(QString(i.path).replace(u'\\', u'/'));
        QString hit = exact.value(f.fileName().toLower());
        if (hit.isEmpty()) hit = loose.value(f.completeBaseName().toLower());
        if (!hit.isEmpty() && kind(hit) == i.kind) out.insert(i.path, amvon::files::standard(hit));
    }
    return out;
}
void MediaLibrary::relinkMissing(const QString &folder, std::function<void(int)> done)
{
    QThreadPool::globalInstance()->start([self = QPointer(this), lost = missing(), folder, done = std::move(done)] {
        const auto found = matches(lost, folder);
        QMetaObject::invokeMethod(qApp, [self, lost, found, done] {
            if (!self) return;
            QSet<QUuid> ids;
            for (const auto &i : lost) if (found.contains(i.path)) ids.insert(i.id);
            self->change(ids, [&](MediaItem &i) { i.path = found.value(i.path, i.path); });
            self->catalog->refresh(self->everything());
            if (done) done(int(ids.size()));
        }, Qt::QueuedConnection);
    });
}

// MARK: Inputs

QUuid MediaLibrary::addInput(const QString &name, const QString &device)
{
    for (const auto &i : inputs()) if (i.path == device) return i.id;
    auto l = all();
    auto at = context->workspace()->media.indexOf(MediaPlaylist::inputsID());
    if (at < 0) { MediaPlaylist p; p.name = QStringLiteral("Video inputs"); p.id = MediaPlaylist::inputsID(); l.append(p); at = l.size() - 1; }
    MediaItem i(name, device, MediaItem::Kind::Input);
    i.scaling = MediaScaling::Fit;
    l[at].items.append(i);
    set(l);
    return i.id;
}

} // namespace amvon
