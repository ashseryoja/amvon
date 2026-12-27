#pragma once
#include "Interchange/Work.h"
#include "ProFormat/Pro.h"
#include <QHash>
#include <QUrl>

namespace amvon {

enum class MediaKind { Image, Video, Audio, Other };
MediaKind mediaKind(const QString &ending);
QString title(MediaKind k);
QString symbol(MediaKind k);

/// A file some presentation, prop or list refers to.
struct MediaReference {
    QUrl url;
    MediaKind kind = MediaKind::Other;
    std::optional<ProSize> pixels;
    std::optional<double> duration;
    /// The same place below a folder every user has, see `medialink::root`. Files from another computer are found by it.
    int root = 0;
    QString below;
    bool operator==(const MediaReference &) const = default;
    /// As it was on the computer that wrote it.
    QString path() const;
    QString name() const { return url.fileName(); }
};

/// Finds and changes the file references inside presentations, props and themes, wherever they are stored.
/// Only the messages around a changed reference are rewritten; everything else keeps its exact bytes.
namespace medialink {
/// Where a file is now, or nothing to leave the reference alone.
using Target = std::function<std::optional<QUrl>(const MediaReference &)>;
QList<MediaReference> references(const WireMessage &m);
QList<MediaReference> references(const ProPresentation &p);
/// Throws when these bytes are damaged.
QList<MediaReference> references(const QByteArray &data, const QString &name = {});
/// Points references elsewhere. Returns how many were changed.
int replace(WireMessage &m, const Target &target);
int replace(ProPresentation &p, const Target &target);

/// One spelling for a path, to compare places that were written on different computers: letters of any case and any composition, forward slashes.
QString key(const QString &path);
/// Finds the file behind a reference the way the live output does: at its place, or by its name in the media folder of the workspace.
QString resolve(const QUrl &u, const QString &mediaFolder);
/// The folders below which ProPresenter stores relative paths: 2 home, 3 documents, 4 downloads, 5 music, 6 pictures, 7 videos, 11 desktop. Empty for others.
QString root(int number);
/// The same folders below the home of this user, for a path of another computer: “/Users/anna/Movies/a.mp4” is “C:/Users/Boris/Videos/a.mp4” here. Empty if the path is not in anybody's home.
QString atHome(const MediaReference &r);
/// A stored location as a reference. Nothing if this message is none.
std::optional<MediaReference> reference(const WireMessage &location);
/// Where the file is on this computer: its own place or the same one below this user's home. If it is in neither, its own place as it was written.
QString here(const MediaReference &r);
}

/// What a media file says about itself in its first bytes.
namespace mediafacts {
/// As the picture is seen, turned the way the camera held it. Nothing if this is no picture.
std::optional<ProSize> pictureSize(const QString &path);
struct Film { double seconds = 0; ProSize pixels{0, 0}; };
/// Length and size of MP4, MOV and M4A files, length of WAV and AIFF. Nothing for other kinds.
std::optional<Film> film(const QString &path);
}

/// A file index for finding media by name, then checking its picture size or length.
class MediaSearch {
public:
    enum class Quality { SimilarName, SameName, Confirmed };
    struct Match { QString path; Quality quality = Quality::SameName; qint64 bytes = 0; bool operator==(const Match &) const = default; };
    void add(const QString &folder, const StopSign &sign = {});
    int fileCount() const { return count; }
    /// Best matches first. A file at the same place below this user's home comes before others of its kind.
    QList<Match> matches(const MediaReference &r) const;
    /// True only if the reference records a size or length and the file has the same.
    static bool agrees(const QString &path, const MediaReference &r);
private:
    static QString key(const QString &s) { return s.normalized(QString::NormalizationForm_C).toCaseFolded(); }
    QHash<QString, QStringList> names, stems;
    int count = 0;
};
QString title(MediaSearch::Quality q);

} // namespace amvon
