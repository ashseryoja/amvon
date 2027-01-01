#include "SlideRenderer.h"
#include "Core/MediaFiles.h"
#include "SystemPicture.h"
#include <QCache>
#include <QColorSpace>
#include <QDateTime>
#include <QFileInfo>
#include <QImageReader>
#include <QMutex>
#include <QSet>
#include <QWaitCondition>
#include <cmath>

namespace amvon {

namespace {
/// Tells a file from another one put in its place. Without a size: it is not there.
struct FileStamp {
    qint64 size = -1, time = 0;
    static FileStamp of(const QString &path) { const QFileInfo i(path); return i.exists() ? FileStamp{i.size(), i.lastModified().toMSecsSinceEpoch()} : FileStamp(); }
    bool isThere() const { return size >= 0; }
    bool operator==(const FileStamp &) const = default;
};
}
struct ImageCache::Private {
    /// A file, and where in it a video begins.
    using Name = std::pair<QString, double>;
    QMutex lock;
    QWaitCondition done;
    /// In kilobytes; the ones not used for longest go first.
    QCache<Name, QImage> known{192 << 10};
    QSet<Name> busy;
    /// Of every file asked for, also when its picture is no longer kept.
    QHash<QString, FileStamp> stamps;
    QMutex smallLock;
    QCache<std::pair<qint64, int>, QImage> small{48 << 10};
};
ImageCache::ImageCache() : d(std::make_unique<Private>()) {}
ImageCache &ImageCache::shared() { static ImageCache c; return c; }

static bool isVideo(const QString &path) { return mediafiles::kind(path) == MediaItem::Kind::Video; }
static QImage read(const QString &path, double start, const std::function<QImage(const QString &, double)> &videoFrame, const std::function<QImage(const QString &)> &documentPage)
{
    constexpr int most = 3840;
    if (isVideo(path)) return videoFrame ? videoFrame(path, start) : QImage();
    if (documentPage && !QFileInfo(path).suffix().compare(QStringLiteral("pdf"), Qt::CaseInsensitive)) return documentPage(path).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QImageReader r(path);
    r.setAutoTransform(true);
    if (const auto s = r.size(); s.width() > most || s.height() > most) r.setScaledSize(s.scaled(most, most, Qt::KeepAspectRatio));
    QImage i = r.read();
    if (i.isNull()) i = systemPicture(path, most);
    if (i.isNull() && videoFrame) i = videoFrame(path, start);
    // Pictures with a colour profile of their own, as phones make them, would look pale.
    if (!i.isNull() && i.colorSpace().isValid() && i.colorSpace() != QColorSpace(QColorSpace::SRgb)) i.convertToColorSpace(QColorSpace(QColorSpace::SRgb));
    return i.isNull() ? i : i.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}
QImage ImageCache::image(const QString &path, double start)
{
    if (path.isEmpty()) return {};
    const Private::Name name(path, start);
    {
        QMutexLocker l(&d->lock);
        // Slides that share a picture ask for it at the same time: one reads, the others wait.
        while (true) {
            if (const auto *i = d->known.object(name)) return *i;
            if (!d->busy.contains(name)) break;
            d->done.wait(&d->lock);
        }
        d->busy.insert(name);
    }
    const auto stamp = FileStamp::of(path);
    const QImage i = stamp.isThere() ? read(path, start, videoFrame, documentPage) : QImage();
    QMutexLocker l(&d->lock);
    d->stamps.insert(path, stamp);
    d->busy.remove(name);
    // What cannot be read is asked for again: the file may arrive later.
    if (!i.isNull()) d->known.insert(name, new QImage(i), qMax<qsizetype>(1, i.sizeInBytes() >> 10));
    d->done.wakeAll();
    return i;
}
QImage ImageCache::image(const ProMedia &m, const QHash<QUrl, QString> &files)
{
    const auto u = m.url();
    return u ? image(files.value(*u), mediafiles::start(m)) : QImage();
}
bool ImageCache::lookAgain()
{
    QHash<QString, FileStamp> was;
    { QMutexLocker l(&d->lock); was = d->stamps; }
    QStringList other;
    for (auto i = was.cbegin(); i != was.cend(); ++i) if (const auto now = FileStamp::of(i.key()); now.isThere() && now != i.value()) other.append(i.key());
    QMutexLocker l(&d->lock);
    for (const auto &name : d->known.keys()) if (other.contains(name.first)) d->known.remove(name);
    for (const auto &path : std::as_const(other)) d->stamps.remove(path);
    return !other.isEmpty();
}
QImage ImageCache::reduced(const QImage &image, double scale)
{
    int halves = 0;
    while (scale * (2 << halves) <= 1 && halves < 6 && (image.width() >> (halves + 1)) > 1 && (image.height() >> (halves + 1)) > 1) ++halves;
    if (!halves) return image;
    const std::pair<qint64, int> key(image.cacheKey(), halves);
    { QMutexLocker l(&d->smallLock); if (const auto *i = d->small.object(key)) return *i; }
    const QImage i = image.scaled(image.width() >> halves, image.height() >> halves, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QMutexLocker l(&d->smallLock);
    d->small.insert(key, new QImage(i), qMax<qsizetype>(1, i.sizeInBytes() >> 10));
    return i;
}

namespace mediafiles {
std::optional<ProSize> size(const QString &path, MediaItem::Kind kind)
{
    QSize s;
    if (kind == MediaItem::Kind::Image) {
        QImageReader r(path);
        s = r.size();
        if (r.transformation() & QImageIOHandler::TransformationRotate90) s.transpose();
    }
    // Some kinds, such as HEIC, only the system can read.
    if (s.isEmpty() && kind != MediaItem::Kind::Audio) s = ImageCache::shared().image(path).size();
    return s.isEmpty() ? std::nullopt : std::optional(ProSize{double(s.width()), double(s.height())});
}
}

} // namespace amvon
