#pragma once
#include "Core/Feature.h"
#include "Interchange/Report.h"
#include "MediaLink.h"

namespace amvon {

/// A place that refers to a media file.
struct MediaUse {
    enum class Kind { Presentation, MediaList, Playlist, Prop, Mask, Macro };
    Kind kind = Kind::Presentation;
    /// The path of a presentation, otherwise a name.
    QString name;
    QString title() const;
    bool operator==(const MediaUse &) const = default;
};

/// Every media file the workspace refers to, and whether it can be found.
struct MediaScan {
    struct Item {
        MediaReference reference;
        QList<MediaUse> uses;
        /// The file in use: at the stored place, or one with the same name in the workspace's media folder. Empty when it is missing.
        QString found;
        qint64 bytes = 0;
        QString id() const { return medialink::key(reference.path()); }
        QString name() const { return reference.name(); }
    };
    QList<Item> items;
    int presentations = 0;
    QStringList damaged;
    /// Libraries inside a ProPresenter folder. Amvon does not write there.
    QStringList readOnly;
    QList<Item> missing() const { QList<Item> l; for (const auto &i : items) if (i.found.isEmpty()) l.append(i); return l; }

    /// What has to be looked through, taken in the main thread.
    struct Input {
        QStringList presentations, readOnly;
        struct Entry { MediaUse use; QList<MediaReference> media; };
        QList<Entry> entries;
        QString mediaFolder;
        explicit Input(const Workspace &ws);
    };
    static MediaScan run(const Input &input, const StopSign &sign = {}, const ProgressReport &progress = {});
};

/// Both work in any thread; documents and lists are changed in the main one, a few at a time.
namespace relinker {
using Map = QHash<QString, QString>; ///< `MediaScan::Item::id` → file
/// Points every use of the given files somewhere else. Presentations are changed as documents, so they get a backup and a check after writing.
Report apply(const Map &map, const MediaScan &scan, AppContext *context, const QString &title = QStringLiteral("Relink media"), const StopSign &sign = {}, const ProgressReport &progress = {});
/// Files the workspace uses from outside its media folder.
QList<MediaScan::Item> outside(const MediaScan &scan, const QString &mediaFolder);
/// Copies them into the media folder and points everything at the copies.
Report gather(const MediaScan &scan, AppContext *context, const StopSign &sign = {}, const ProgressReport &progress = {});
}

} // namespace amvon
