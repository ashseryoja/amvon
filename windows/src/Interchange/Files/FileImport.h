#pragma once
#include "Bundles.h"
#include "Interchange/Bible/BibleShelf.h"
#include "Interchange/Settings.h"

namespace amvon {

/// Imports a mixed pile of files: documents, slides, pictures, presentations, bundles and Bibles.
namespace fileimport {
enum class Kind { Text, PowerPoint, Pdf, Picture, Presentation, Bundle, Bible, Backup, Media, Other };
QString title(Kind k);
QString symbol(Kind k);
Kind kind(const QString &path);
/// Files inside dropped folders, without those Amvon cannot use.
QStringList expand(const QStringList &paths, int limit = 2000);

struct Options {
    QString library;
    LyricOptions lyrics;
    std::optional<ThemeReference> theme;
    SlideMode powerPoint = SlideMode::Layout;
    bool fills = false;
    ConflictPolicy policy = ConflictPolicy::KeepBoth;
};
/// Works in any thread. When it is stopped, the report says what was done until then.
Report run(const QStringList &paths, const Options &o, AppContext *context, BibleShelf *shelf, const StopSign &sign = {}, const ProgressReport &progress = {});
}

/// Writes chosen presentations, or a playlist in its order, in one of the export formats.
namespace exportrun {
struct Song { QString path; std::optional<QString> arrangement; bool operator==(const Song &) const = default; };
QList<Song> songs(const Playlist &p);
/// The ending when everything goes into one file, or nothing when a folder has to be chosen.
std::optional<QString> singleFile(ExportOptions::Format f, qsizetype songs, bool isPlaylist);
Report run(const QList<Song> &songs, const std::optional<Playlist> &playlist, const ExportOptions &o, const std::optional<ThemeReference> &theme, const QString &target, AppContext *context, const StopSign &sign = {}, const ProgressReport &progress = {});
}

} // namespace amvon
