#include "SlideRenderer.h"
#include "SystemPicture.h"
#include <QCache>
#include <QColorSpace>
#include <QFileInfo>
#include <QImageReader>
#include <QMutex>
#include <QSet>
#include <QWaitCondition>
#include <cmath>

namespace amvon {

struct ImageCache::Private {
    QMutex lock;
    QWaitCondition done;
    /// In kilobytes; the ones not used for longest go first.
    QCache<QString, QImage> known{192 << 10};
    QSet<QString> busy;
    QMutex smallLock;
    QCache<std::pair<qint64, int>, QImage> small{48 << 10};
};
ImageCache::ImageCache() : d(std::make_unique<Private>()) {}
ImageCache &ImageCache::shared() { static ImageCache c; return c; }

static bool isVideo(const QString &path)
{
    static const QSet<QString> all{QStringLiteral("mp4"), QStringLiteral("mov"), QStringLiteral("m4v"), QStringLiteral("avi"), QStringLiteral("mkv"), QStringLiteral("webm"), QStringLiteral("wmv"), QStringLiteral("mpg"), QStringLiteral("mpeg"), QStringLiteral("mts"), QStringLiteral("m2ts"), QStringLiteral("ts"), QStringLiteral("mxf"), QStringLiteral("flv"), QStringLiteral("3gp"), QStringLiteral("ogv"), QStringLiteral("asf"), QStringLiteral("vob")};
    return all.contains(QFileInfo(path).suffix().toLower());
}
static QImage read(const QString &path, const std::function<QImage(const QString &)> &videoFrame, const std::function<QImage(const QString &)> &documentPage)
{
    constexpr int most = 3840;
    if (isVideo(path)) return videoFrame ? videoFrame(path) : QImage();
    if (documentPage && !QFileInfo(path).suffix().compare(QStringLiteral("pdf"), Qt::CaseInsensitive)) return documentPage(path).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QImageReader r(path);
    r.setAutoTransform(true);
    if (const auto s = r.size(); s.width() > most || s.height() > most) r.setScaledSize(s.scaled(most, most, Qt::KeepAspectRatio));
    QImage i = r.read();
    if (i.isNull()) i = systemPicture(path, most);
    if (i.isNull() && videoFrame) i = videoFrame(path);
    // Pictures with a colour profile of their own, as phones make them, would look pale.
    if (!i.isNull() && i.colorSpace().isValid() && i.colorSpace() != QColorSpace(QColorSpace::SRgb)) i.convertToColorSpace(QColorSpace(QColorSpace::SRgb));
    return i.isNull() ? i : i.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}
QImage ImageCache::image(const QString &path)
{
    if (path.isEmpty()) return {};
    {
        QMutexLocker l(&d->lock);
        // Slides that share a picture ask for it at the same time: one reads, the others wait.
        while (true) {
            if (const auto *i = d->known.object(path)) return *i;
            if (!d->busy.contains(path)) break;
            d->done.wait(&d->lock);
        }
        d->busy.insert(path);
    }
    const QImage i = QFileInfo::exists(path) ? read(path, videoFrame, documentPage) : QImage();
    QMutexLocker l(&d->lock);
    d->busy.remove(path);
    // What cannot be read is asked for again: the file may arrive later.
    if (!i.isNull()) d->known.insert(path, new QImage(i), qMax<qsizetype>(1, i.sizeInBytes() >> 10));
    d->done.wakeAll();
    return i;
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

} // namespace amvon
