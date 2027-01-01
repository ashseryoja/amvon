#pragma once
#include "Core/Feature.h"
#include <QCache>
#include <QImage>
#include <QSet>
#include <QSizeF>
#include <QThreadPool>
#include <functional>

namespace amvon {

/// One look into a file, on a worker thread.
struct FileLook {
    bool ok = false;
    double duration = 0;
    QSizeF size;
    QImage picture;
    /// `at`: also a picture from this place, no larger than `side`.
    static FileLook at(const QString &path, bool wantsVideo, std::optional<double> at = {}, int side = 480);
};

/// What is known about the files in the bins: length, size, problems and thumbnails. Everything is read in the background.
class MediaCatalog : public QObject {
    Q_OBJECT
public:
    enum class Problem { None, Missing, Damaged, NoAccess };
    static QString brief(Problem p);
    static QString words(Problem p);
    struct Info {
        std::optional<double> duration;
        QSizeF size;
        Problem problem = Problem::None;
        bool operator==(const Info &) const = default;
    };
    explicit MediaCatalog(AppContext *c, const QString &cacheFolder = {});
    ~MediaCatalog() override;
    std::optional<QString> path(const MediaItem &i) const;
    bool isMissing(const MediaItem &i) const { return i.kind != MediaItem::Kind::Input && known.value(i.path).problem == Problem::Missing; }
    /// Nothing until it was read.
    const Info *info(const MediaItem &i) const { const auto x = known.constFind(i.path); return x == known.constEnd() ? nullptr : &*x; }
    /// Reads a file's details once.
    void want(const MediaItem &i);
    /// Files may come and go while the program is in the background.
    void refresh(const QList<MediaItem> &items);
    /// The picture for the grid: at once when it is there already, otherwise `done` is called later on the main thread. Nothing for sound.
    QImage thumbnail(const MediaItem &i, QObject *who, std::function<void(const QImage &)> done);
    /// For slides that show a video. On any thread.
    static QImage videoFrame(const QString &path, double start = 0);
    /// Waits until nothing is read any more.
    void finish();
signals:
    void changed(const QString &path);
private:
    static Info read(const std::optional<QString> &path, MediaItem::Kind kind);
    static QImage small(const QString &path, bool isVideo, double time, const QString &folder, const QString &key);
    AppContext *context;
    const QString folder;
    QHash<QString, Info> known;
    QSet<QString> asked;
    QCache<QString, QImage> cache;
    /// Only a few files are read at a time, so that opening a large bin does not disturb what plays. Thumbnails in view go first.
    QThreadPool pool;
};

} // namespace amvon
