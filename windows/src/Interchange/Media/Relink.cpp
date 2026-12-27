#include "Relink.h"
#include "Core/Documents.h"
#include "Interchange/ProPresenter/Import.h"
#include <QFileInfo>
#include <QStorageInfo>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace amvon {

using Level = Report::Level;
using Kind = MediaUse::Kind;

QString MediaUse::title() const
{
    const QString q = u"“"_s + name + u"”"_s;
    switch (kind) {
    case Kind::Presentation: return QFileInfo(name).completeBaseName();
    case Kind::MediaList: return q + u" in the media bin"_s;
    case Kind::Playlist: return u"Playlist "_s + q;
    case Kind::Prop: return u"Prop "_s + q;
    case Kind::Mask: return u"Mask "_s + q;
    case Kind::Macro: return u"Macro "_s + q;
    }
    return q;
}

static MediaReference referenceTo(const QString &path, MediaKind kind) { MediaReference r; r.url = QUrl::fromLocalFile(path); r.kind = kind; return r; }
static MediaReference referenceTo(const MediaItem &i) { return referenceTo(i.path, i.kind == MediaItem::Kind::Audio ? MediaKind::Audio : i.kind == MediaItem::Kind::Video ? MediaKind::Video : MediaKind::Image); }
static bool isMedia(const Command &c) { return (c.kind == Command::Kind::Media || c.kind == Command::Kind::Audio) && c.item && c.item->kind != MediaItem::Kind::Input; }

MediaScan::Input::Input(const Workspace &ws) : mediaFolder(ws.mediaPath())
{
    for (const auto &l : ws.libraries()) if (propresenter::Source::contains(l.path)) readOnly.append(l.name); else presentations += ws.presentations(l);
    auto slide = [](const QByteArray &d) { const auto w = WireMessage::parse(d); return w ? medialink::references(*w) : QList<MediaReference>(); };
    for (const auto &l : ws.media.items()) { Entry e{{Kind::MediaList, l.name}, {}}; for (const auto &i : l.items) if (i.kind != MediaItem::Kind::Input) e.media.append(referenceTo(i)); entries.append(e); }
    for (const auto &p : ws.playlists.items()) { Entry e{{Kind::Playlist, p.name}, {}}; for (const auto &i : p.items) if (i.content.kind == PlaylistItem::Content::Kind::Media) e.media.append(referenceTo(i.content.path, mediaKind(QFileInfo(i.content.path).suffix()))); entries.append(e); }
    for (const auto &p : ws.props.items()) entries.append({{Kind::Prop, p.name}, slide(p.slide)});
    for (const auto &m : ws.masks.items()) entries.append({{Kind::Mask, m.name}, slide(m.slide)});
    for (const auto &m : ws.macros.items()) { Entry e{{Kind::Macro, m.name}, {}}; for (const auto &c : m.commands) if (isMedia(c)) e.media.append(referenceTo(*c.item)); entries.append(e); }
}
MediaScan MediaScan::run(const Input &input, const StopSign &sign, const ProgressReport &progress)
{
    MediaScan out;
    QHash<QString, qsizetype> index;
    auto add = [&](const MediaReference &r, const MediaUse &use) {
        const QString path = r.path();
        if (path.isEmpty() || r.kind == MediaKind::Other) return;
        const QString k = medialink::key(path);
        if (const auto i = index.constFind(k); i != index.constEnd()) {
            auto &x = out.items[*i];
            if (x.uses.last() != use) x.uses.append(use);
            if (!x.reference.pixels) x.reference.pixels = r.pixels;
            if (!x.reference.duration) x.reference.duration = r.duration;
            return;
        }
        QString file = medialink::resolve(QUrl::fromLocalFile(path), input.mediaFolder);
        // Slides also remember the place below the home of the user, which is found under another name of the user.
        if (file.isEmpty() && r.root == 2 && !r.below.isEmpty()) if (const QFileInfo f(medialink::root(2) + u'/' + r.below); f.isFile()) file = f.filePath();
        index.insert(k, out.items.size());
        out.items.append({r, {use}, file, file.isEmpty() ? 0 : QFileInfo(file).size()});
    };
    out.readOnly = input.readOnly;
    for (qsizetype i = 0; i < input.presentations.size(); ++i) {
        sign.check();
        if (i % 10 == 0) tell(progress, u"Reading presentations"_s, i, input.presentations.size());
        const auto &u = input.presentations[i];
        const auto d = files::read(u);
        const auto w = d ? WireMessage::parse(*d) : std::nullopt;
        if (!w) { out.damaged.append(QFileInfo(u).completeBaseName()); continue; }
        ++out.presentations;
        for (const auto &r : medialink::references(*w)) add(r, {Kind::Presentation, u});
    }
    for (const auto &e : input.entries) for (const auto &r : e.media) add(r, e.use);
    std::stable_sort(out.items.begin(), out.items.end(), [](const Item &a, const Item &b) {
        if (a.found.isEmpty() != b.found.isEmpty()) return a.found.isEmpty();
        return a.uses.size() != b.uses.size() ? a.uses.size() > b.uses.size() : a.name() < b.name();
    });
    return out;
}

Report relinker::apply(const Map &map, const MediaScan &scan, AppContext *context, const QString &title, const StopSign &sign, const ProgressReport &progress)
{
    Report report(title);
    Workspace &ws = *context->workspace();
    const auto place = [&](const QString &path) { return map.value(medialink::key(path)); };
    const medialink::Target target = [&](const MediaReference &r) { const QString to = place(r.path()); return to.isEmpty() ? std::nullopt : std::optional(QUrl::fromLocalFile(to)); };

    QStringList files;
    for (const auto &i : scan.items) if (map.contains(i.id())) for (const auto &u : i.uses) if (u.kind == Kind::Presentation && !files.contains(u.name)) files.append(u.name);
    int changed = 0;
    for (qsizetype i = 0; i < files.size(); ++i) {
        if (sign.isOn()) { report.cancelled = true; break; }
        if (progress) try { tell(progress, u"Changing presentations"_s, i, files.size()); } catch (const Stopped &) { report.cancelled = true; break; }
        const QString error = work::onMain([&]() -> QString {
            auto *documents = context->documents();
            const bool wasOpen = documents->opened(files[i]);
            QString error;
            auto *d = documents->document(files[i], &error);
            if (d) {
                d->edit(title, [&](ProPresentation &p) { medialink::replace(p, target); });
                if (!d->save()) error = d->error();
            }
            if (!wasOpen) documents->close(files[i]);
            return error;
        });
        if (error.isEmpty()) ++changed; else report.add(Level::Failed, QFileInfo(files[i]).completeBaseName(), error);
    }
    if (!report.cancelled) work::onMain([&] {
        auto moved = [&](MediaItem i) { if (i.kind != MediaItem::Kind::Input) if (const QString to = place(i.path); !to.isEmpty()) i.path = to; return i; };
        auto slide = [&](const QByteArray &d) { auto w = WireMessage::parse(d); return w && medialink::replace(*w, target) > 0 ? w->encoded() : d; };
        int places = 0;
        auto update = [&](auto &store, auto change) {
            auto l = store.items();
            int n = 0;
            for (auto &x : l) { const auto old = x; change(x); n += !(x == old); }
            if (!n) return;
            places += n;
            store.set(l);
            store.save();
        };
        update(ws.media, [&](MediaPlaylist &l) { for (auto &i : l.items) i = moved(i); });
        update(ws.playlists, [&](Playlist &p) { for (auto &i : p.items) if (i.content.kind == PlaylistItem::Content::Kind::Media) if (const QString to = place(i.content.path); !to.isEmpty()) i.content.path = to; });
        update(ws.props, [&](PropSpec &p) { p.slide = slide(p.slide); });
        update(ws.masks, [&](MaskSpec &m) { m.slide = slide(m.slide); });
        update(ws.macros, [&](MacroSpec &m) { for (auto &c : m.commands) if (isMedia(c)) c.item = moved(*c.item); });
        if (places) report.add(Level::Done, plural(places, "other place") + u" updated"_s, u"Media bin, playlists, props, masks and macros."_s);
    });
    if (changed) report.add(Level::Done, plural(changed, "presentation") + u" changed"_s, u"The versions from before are in Backups."_s);
    return report;
}
static bool isInside(const QString &path, const QString &folder) { return medialink::key(path).startsWith(medialink::key(folder) + u'/'); }
QList<MediaScan::Item> relinker::outside(const MediaScan &scan, const QString &mediaFolder)
{
    QList<MediaScan::Item> l;
    for (const auto &i : scan.items) if (!i.found.isEmpty() && (!isInside(i.found, mediaFolder) || medialink::key(i.found) != i.id())) l.append(i);
    return l;
}
Report relinker::gather(const MediaScan &scan, AppContext *context, const StopSign &sign, const ProgressReport &progress)
{
    const QString folder = context->workspace()->mediaPath(), backups = context->workspace()->backupsPath();
    const auto l = outside(scan, folder);
    Report report(u"Gather media"_s);
    Map map;
    int copied = 0;
    qint64 bytes = 0, need = 0;
    for (const auto &i : l) if (!isInside(i.found, folder)) need += i.bytes;
    if (const qint64 free = QStorageInfo(context->workspace()->root).bytesAvailable(); free > 0 && need > free - (qint64(1) << 30)) {
        report.add(Level::Failed, u"Not enough space on the disk"_s, byteSize(need) + u" are needed and "_s + byteSize(free) + u" are free. Nothing was copied."_s);
        return report;
    }
    for (qsizetype i = 0; i < l.size(); ++i) {
        const auto &x = l[i];
        if (sign.isOn()) { report.cancelled = true; break; }
        if (progress) try { tell(progress, u"Copying media"_s, i, l.size()); } catch (const Stopped &) { report.cancelled = true; break; }
        if (isInside(x.found, folder)) { map.insert(x.id(), x.found); continue; } // already here, only the stored place is old
        try {
            const auto r = safecopy::copy(x.found, folder, {}, ConflictPolicy::KeepBoth, backups);
            if (r.outcome == safecopy::Outcome::Copied) { ++copied; bytes += x.bytes; }
            map.insert(x.id(), r.path);
        } catch (const Failure &e) { report.add(Level::Failed, x.name(), e.text()); }
    }
    if (copied) report.add(Level::Done, plural(copied, "file") + u" copied"_s, byteSize(bytes));
    if (map.isEmpty()) { if (report.lines.isEmpty() && !report.cancelled) report.add(Level::Done, u"All media is already in the workspace"_s); return report; }
    // Whatever was copied is linked even after a stop, so no copy is left unused.
    report.lines += apply(map, scan, context, u"Gather media"_s).lines;
    return report;
}

} // namespace amvon
