#include "FileImport.h"
#include "Core/Documents.h"
#include "Documents.h"
#include "Exporter.h"
#include "Interchange/Bible/BibleFiles.h"
#include "Interchange/Media/MediaLink.h"
#include "PowerPoint.h"
#include <QCollator>
#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace amvon {

using Level = Report::Level;
static QString titleOf(const QString &path) { return QFileInfo(path).completeBaseName(); }

namespace fileimport {

QString title(Kind k)
{
    static const QString names[] = {u"Text"_s, u"PowerPoint"_s, u"PDF"_s, u"Picture"_s, u"Presentation"_s, u"Bundle"_s, u"Bible"_s, u"Backup"_s, u"Video or sound"_s, u"Unknown"_s};
    return names[int(k)];
}
QString symbol(Kind k)
{
    static const QString names[] = {u"text.alignleft"_s, u"rectangle.on.rectangle"_s, u"doc.richtext"_s, u"photo"_s, u"doc"_s, u"shippingbox"_s, u"book.closed"_s, u"clock.arrow.circlepath"_s, u"film"_s, u"questionmark.circle"_s};
    return names[int(k)];
}
Kind kind(const QString &path)
{
    const QFileInfo file(path);
    const QString e = file.suffix().toLower();
    static const QStringList bible{u"usfm"_s, u"sfm"_s, u"osis"_s, u"xml"_s};
    if (QStringList{u"pptx"_s, u"ppt"_s, u"ppsx"_s, u"potx"_s}.contains(e)) return Kind::PowerPoint;
    if (e == u"pdf") return Kind::Pdf;
    if (e == u"pro") return Kind::Presentation;
    if (e == u"amvonbackup") return Kind::Backup;
    const QString module = QString::fromLatin1(biblemodule::fileExtension);
    if (!file.fileName().compare(QLatin1String(biblemodule::metadataName), Qt::CaseInsensitive)) return Kind::Other; // read together with the module
    if (bible.contains(e) || e == u"spb" || e == module) return Kind::Bible;
    if (e == u"zip") {
        try {
            const ZipReader z(path);
            bool book = false;
            for (const auto &x : z.entries()) {
                const QString ending = QFileInfo(x.name).suffix().toLower();
                if (ending == u"pro") return Kind::Bundle;
                book = book || bible.contains(ending) || ending == module;
            }
            return book ? Kind::Bible : Kind::Other;
        } catch (const Failure &) { return Kind::Other; }
    }
    if (textimport::extensions().contains(e)) return Kind::Text;
    if (bundles::extensions.contains(e)) return Kind::Bundle;
    if (pictureimport::extensions().contains(e)) return Kind::Picture;
    const auto m = mediaKind(e);
    return m == MediaKind::Video || m == MediaKind::Audio ? Kind::Media : Kind::Other;
}
QStringList expand(const QStringList &paths, int limit)
{
    QStringList out;
    QSet<QString> seen;
    auto take = [&](const QString &p) { if (out.size() < limit && !seen.contains(medialink::key(p))) { seen.insert(medialink::key(p)); out.append(p); } };
    QCollator order;
    order.setNumericMode(true);
    order.setCaseSensitivity(Qt::CaseInsensitive);
    for (const auto &given : paths) {
        const QString p = files::standard(given);
        if (!QFileInfo(p).isDir()) { take(p); continue; }
        QStringList inside;
        filesBelow(p, [&](const QFileInfo &f) { if (const Kind k = kind(f.filePath()); k != Kind::Other && k != Kind::Media) inside.append(f.filePath()); return inside.size() < limit; });
        std::sort(inside.begin(), inside.end(), [&](const QString &a, const QString &b) { return order.compare(a, b) < 0; });
        for (const auto &f : inside) take(f);
    }
    return out;
}

Report run(const QStringList &paths, const Options &o, AppContext *context, BibleShelf *shelf, const StopSign &sign, const ProgressReport &progress)
{
    auto &ws = *context->workspace();
    Report report(u"Import"_s);
    struct Made { QString path; qsizetype slides; };
    QList<Made> made;
    struct Start { DeckBuilder builder; QString media, backups, library; bool copies; };
    const Start s = work::onMain([&] {
        QString folder = ws.librariesPath() + u'/' + files::safeName(o.library);
        for (const auto &l : ws.libraries()) if (l.name == o.library) folder = l.path;
        return Start{DeckBuilder(ws.themeSlide(o.theme), ws.groupColors.items()), ws.mediaPath(), ws.backupsPath(), folder, ws.copiesMedia()};
    });
    auto add = [&](const ProPresentation &p) { made.append({work::onMain([&] { return addPresentation(ws, p, o.library); }), p.cues.size()}); };
    QStringList pictures;
    for (const auto &p : paths) if (kind(p) == Kind::Picture) pictures.append(p);
    const QString place = u"“"_s + o.library + u"”"_s;
    for (const auto &path : paths) {
        const QString title = titleOf(path), file = QFileInfo(path).fileName();
        try {
            sign.check();
            tell(progress, u"Reading "_s + file);
            switch (kind(path)) {
            case Kind::Text: {
                const auto deck = lyrics::parse(textimport::text(path), {}, o.lyrics);
                if (deck.slideCount() == 0) throw Failure(Failure::Kind::Empty, file);
                add(s.builder.presentation(deck.title.value_or(title), deck));
                break;
            }
            case Kind::PowerPoint: {
                if (path.endsWith(u".ppt", Qt::CaseInsensitive)) throw Failure(Failure::Kind::OldOffice, file);
                const auto r = powerpoint::read(path, o.powerPoint, s.builder, s.media, sign, progress);
                add(r.presentation);
                for (const auto &n : r.notes) report.add(Level::Note, file, n);
                break;
            }
            case Kind::Pdf: add(pictureimport::pdf(path, s.builder, s.media, sign, progress)); break;
            case Kind::Picture: {
                // All pictures together make one presentation, in the place of the first one.
                if (pictures.isEmpty()) continue;
                const QStringList all = std::exchange(pictures, {});
                const QString name = all.size() == 1 ? title : QFileInfo(QFileInfo(path).path()).fileName();
                const auto r = pictureimport::pictures(all, name, s.builder, o.fills, s.media, s.copies, sign, progress);
                add(r.presentation);
                for (const auto &n : r.skipped) report.add(Level::Failed, n, u"Not a picture Amvon can read."_s);
                break;
            }
            case Kind::Presentation: {
                const auto data = files::read(path);
                if (!data) throw Failure(Failure::Kind::Missing, file);
                const auto p = ProPresentation::parse(*data);
                if (!p) throw Failure(Failure::Kind::Unreadable, file);
                const auto r = safecopy::copy(path, s.library, {}, o.policy, s.backups);
                switch (r.outcome) {
                case safecopy::Outcome::Replaced: work::onMain([&] { if (auto *d = context->documents()->opened(r.path)) d->reloadFromDisk(); }); [[fallthrough]];
                case safecopy::Outcome::Copied: made.append({r.path, p->cues.size()}); break;
                case safecopy::Outcome::Identical: report.add(Level::Skipped, title, u"The same file is already in "_s + place + u'.'); break;
                case safecopy::Outcome::Kept: report.add(Level::Skipped, title, u"Another version is already in "_s + place + u" and stays."_s); break;
                }
                break;
            }
            case Kind::Bundle: {
                const auto r = bundles::read(path, {}, o.policy, context, sign, progress);
                report.lines += r.lines;
                report.cancelled = report.cancelled || r.cancelled;
                break;
            }
            case Kind::Bible: {
                if (!shelf) throw Failure(Failure::Kind::UnknownKind, file);
                const auto r = shelf->add(path, sign);
                report.add(r.isNew ? Level::Done : Level::Skipped, u"“"_s + r.info.name + u"”"_s, r.isNew ? u"Added to Bibles, "_s + plural(r.info.verses, "verse") + u'.' : u"This Bible is already here."_s);
                break;
            }
            case Kind::Backup: report.add(Level::Skipped, file, u"This is a backup of a whole workspace. Open it on the Backups page."_s); break;
            case Kind::Media: report.add(Level::Skipped, file, u"Videos and sounds go into the media and audio bins: drop them there."_s); break;
            case Kind::Other: throw Failure(Failure::Kind::UnknownKind, file);
            }
        } catch (const Stopped &) { report.cancelled = true; }
        catch (const Failure &e) { report.add(Level::Failed, file, e.text()); }
        if (report.cancelled) break;
    }
    work::onMain([&] { ws.reloadLibraries(); });
    for (qsizetype i = 0; i < made.size(); ++i) report.lines.insert(i, {Level::Done, u"“"_s + titleOf(made[i].path) + u"”"_s, plural(made[i].slides, "slide") + u" in "_s + place + u'.'});
    if (!made.isEmpty()) report.opens = report.location = made.first().path;
    return report;
}

} // namespace fileimport

namespace exportrun {

using Format = ExportOptions::Format;
QList<Song> songs(const Playlist &p)
{
    QList<Song> l;
    for (const auto &i : p.items) if (i.content.kind == PlaylistItem::Content::Kind::Presentation) l.append({i.content.path, i.content.arrangement});
    return l;
}
std::optional<QString> singleFile(Format f, qsizetype songs, bool isPlaylist)
{
    const auto when = [](bool yes, const QString &e) { return yes ? std::optional(e) : std::nullopt; };
    switch (f) {
    case Format::Bundle: return bundles::extension;
    case Format::Pdf: return when(songs == 1 || isPlaylist, u"pdf"_s);
    case Format::Text: return when(songs == 1 || isPlaylist, u"txt"_s);
    case Format::Pro: return when(songs == 1 && !isPlaylist, u"pro"_s);
    case Format::Png: break;
    }
    return std::nullopt;
}
static ProPresentation open(const Song &s)
{
    const auto d = files::read(s.path);
    if (!d) throw Failure(Failure::Kind::Missing, titleOf(s.path));
    auto p = ProPresentation::parse(*d);
    if (!p) throw Failure(Failure::Kind::Unreadable, titleOf(s.path));
    if (s.arrangement) for (const auto &a : p->arrangements) if (a.id() == *s.arrangement) { p->setSelectedArrangementID(s.arrangement); break; }
    return *p;
}
Report run(const QList<Song> &chosen, const std::optional<Playlist> &playlist, const ExportOptions &o, const std::optional<ThemeReference> &theme, const QString &target, AppContext *context, const StopSign &sign, const ProgressReport &progress)
{
    auto &ws = *context->workspace();
    QList<Song> songs = chosen;
    const QString name = playlist ? playlist->name : songs.size() == 1 ? titleOf(songs.first().path) : plural(songs.size(), "presentation");
    Report report(u"Export “"_s + name + u"”"_s);
    int done = 0;
    struct Start { std::optional<ProSlide> look, verses; std::optional<BundleSource> bundle; QString media; };
    const Start start = work::onMain([&] {
        context->documents()->saveAll();
        for (auto &s : songs) s.path = ws.locate(s.path);
        Start x{o.usesLook ? ws.themeSlide(theme) : std::nullopt, o.usesLook ? context->live()->scriptureLook() : std::nullopt, {}, ws.mediaPath()};
        if (o.format == Format::Bundle) {
            QStringList paths;
            for (const auto &s : songs) paths.append(s.path);
            // The theme on screen goes along, so the slides look the same there.
            x.bundle.emplace(name, paths, playlist, theme ? QStringList{theme->theme} : QStringList(), ws);
        }
        return x;
    });
    const auto slides = [&](const ProPresentation &p) { return exporter::slides(p, start.look, start.verses, start.media, o.skipsDisabled); };
    const QString file = QFileInfo(target).fileName();
    try {
        if (start.bundle) {
            report = bundles::write(*start.bundle, target, sign, progress);
            report.location = target;
            return report;
        }
        const bool single = singleFile(o.format, songs.size(), playlist.has_value()).has_value();
        if (single && o.format != Format::Pro) {
            QList<ExportSlide> all;
            QString text;
            for (const auto &s : songs) {
                sign.check();
                try {
                    const auto p = open(s);
                    ++done;
                    if (o.format == Format::Pdf) all += slides(p);
                    else text += (songs.size() > 1 ? (text.isEmpty() ? QString() : u"\n\n"_s) + titleOf(s.path) + u"\n\n"_s : QString()) + exporter::text(p, o.groupNames, o.skipsDisabled);
                } catch (const Failure &e) { report.add(Level::Failed, titleOf(s.path), e.text()); }
            }
            if (!done) return report;
            if (o.format == Format::Pdf) exporter::pdf(all, name, target, o, start.media, sign, progress); else writeFile(target, text.toUtf8());
            report.add(Level::Done, file, o.format == Format::Pdf ? plural(all.size(), "slide") + u" of "_s + plural(done, "presentation") + u'.' : u"Words of "_s + plural(done, "presentation") + u'.');
            report.location = target;
            return report;
        }
        if (single) {
            open(songs.first());
            writeFile(target, files::read(songs.first().path).value_or(QByteArray()));
            report.add(Level::Done, file);
            report.location = target;
            return report;
        }
        // Several files go into the chosen folder; a playlist gets a folder of its own there.
        const QString folder = playlist ? files::freePath(target, files::safeName(name), QString()) : target;
        if (!QDir().mkpath(folder)) throw Failure(Failure::Kind::Disk, u"The folder “"_s + QFileInfo(folder).fileName() + u"” could not be made."_s);
        QString last;
        for (qsizetype i = 0; i < songs.size(); ++i) {
            const auto &s = songs[i];
            const QString title = titleOf(s.path), n = files::safeName((playlist ? QString::number(i + 1).rightJustified(2, u'0') + u' ' : QString()) + title);
            sign.check();
            tell(progress, title, i, songs.size());
            try {
                const auto p = open(s);
                switch (o.format) {
                case Format::Text: last = files::freePath(folder, n, u".txt"_s); writeFile(last, exporter::text(p, o.groupNames, o.skipsDisabled).toUtf8()); break;
                case Format::Pdf: last = files::freePath(folder, n, u".pdf"_s); exporter::pdf(slides(p), title, last, o, start.media, sign, progress); break;
                case Format::Png: last = exporter::pictures(slides(p), n, folder, o, start.media, sign, progress); break;
                default: last = files::freePath(folder, n, u".pro"_s); writeFile(last, files::read(s.path).value_or(QByteArray())); break;
                }
                ++done;
            } catch (const Failure &e) { report.add(Level::Failed, title, e.text()); }
        }
        if (done) { report.add(Level::Done, plural(done, "presentation") + u" exported"_s, u"Into the folder “"_s + QFileInfo(folder).fileName() + u"”."_s); report.location = playlist ? folder : last; }
    } catch (const Stopped &) {
        report.cancelled = true;
        if (done) report.add(Level::Note, plural(done, "presentation") + u" exported before you stopped"_s);
    } catch (const Failure &e) { report.add(Level::Failed, name, e.text()); }
    return report;
}

} // namespace exportrun

} // namespace amvon
