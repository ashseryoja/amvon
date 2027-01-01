#include "Catalog.h"
#include "MediaAudio/Engine/Feed.h"
#include <QCryptographicHash>
#include <QEventLoop>
#include <QImageReader>
#include <QMediaMetaData>
#include <QMediaPlayer>
#include <QStandardPaths>
#include <QTimer>
#include <QVideoFrame>
#include <QVideoSink>
#include <cerrno>
#include <cmath>
#ifndef Q_OS_WIN
#include <fcntl.h>
#include <unistd.h>
#endif

namespace amvon {

namespace {
/// The file is there, but this program is not allowed to read it.
bool isForbidden(const QString &path)
{
#ifdef Q_OS_WIN
    QFile f(path);
    return !f.open(QIODevice::ReadOnly) && f.error() == QFileDevice::PermissionsError;
#else
    const int f = ::open(QFile::encodeName(path).constData(), O_RDONLY);
    if (f >= 0) { ::close(f); return false; }
    return errno == EPERM || errno == EACCES;
#endif
}
std::atomic<bool> isOver = false;
}

FileLook FileLook::at(const QString &path, bool wantsVideo, std::optional<double> at, int side)
{
    FileLook r;
    QMediaPlayer p;
    QVideoSink sink;
    QEventLoop loop;
    QTimer limit;
    limit.setSingleShot(true);
    QObject::connect(&limit, &QTimer::timeout, &loop, &QEventLoop::quit);
    bool loaded = false;
    double asked = 0;
    QObject::connect(&p, &QMediaPlayer::errorOccurred, &loop, &QEventLoop::quit, Qt::QueuedConnection);
    QObject::connect(&p, &QMediaPlayer::mediaStatusChanged, &loop, [&](QMediaPlayer::MediaStatus s) {
        if (s == QMediaPlayer::InvalidMedia) { loop.quit(); return; }
        if (s != QMediaPlayer::LoadedMedia || loaded) return;
        loaded = true;
        r.duration = double(p.duration()) / 1000;
        r.ok = r.duration > 0 && (p.hasVideo() || p.hasAudio());
        if (wantsVideo && p.hasVideo()) {
            r.size = p.metaData().value(QMediaMetaData::Resolution).toSizeF();
            const int turn = p.metaData().value(QMediaMetaData::Orientation).toInt();
            if (std::abs(turn) % 180 == 90) r.size.transpose();
        }
        if (!r.ok || !at || !p.hasVideo()) { loop.quit(); return; }
        // The first picture is often black; look a little further in.
        asked = std::min(*at + std::min(1.0, r.duration * 0.1), std::max(0.0, r.duration - 0.05));
        p.setPosition(qint64(asked * 1000));
        p.pause();
        limit.start(4000);
    });
    QObject::connect(&sink, &QVideoSink::videoFrameChanged, &loop, [&](const QVideoFrame &f) {
        if (!f.isValid() || !r.picture.isNull() || !loaded) return;
        r.picture = f.toImage();
        if (!r.picture.isNull()) loop.quit();
    }, Qt::QueuedConnection);
    if (at) p.setVideoSink(&sink);
    p.setSource(QUrl::fromLocalFile(path));
    limit.start(15000);
    loop.exec();
    if (!r.picture.isNull()) {
        if (std::max(r.picture.width(), r.picture.height()) > side) r.picture = r.picture.scaled(side, side, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        r.picture = r.picture.convertToFormat(QImage::Format_RGB32);
    }
    return r;
}

QString MediaCatalog::brief(Problem p) { return p == Problem::Missing ? QStringLiteral("Missing") : p == Problem::Damaged ? QStringLiteral("Cannot be played") : p == Problem::NoAccess ? QStringLiteral("No permission") : QString(); }
QString MediaCatalog::words(Problem p)
{
    return p == Problem::Missing ? QStringLiteral("The file is missing") : p == Problem::Damaged ? QStringLiteral("The file cannot be played")
         : p == Problem::NoAccess ? QStringLiteral("Amvon may not read this file. Look at its permissions: right-click it in File Explorer, Properties, Security") : QString();
}
MediaCatalog::MediaCatalog(AppContext *c, const QString &f) : context(c),
#ifdef Q_OS_WIN
    folder(!f.isEmpty() ? f : QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Amvon/Thumbnails"))
#else
    folder(!f.isEmpty() ? f : QDir::tempPath() + QStringLiteral("/Amvon development/Thumbnails"))
#endif
{
    cache.setMaxCost(400);
    pool.setMaxThreadCount(3);
    pool.setObjectName(QStringLiteral("Amvon looks into files"));
    // Threads with an event loop of their own must not end between two files: starting the players again would take longer than the look.
    pool.setExpiryTimeout(10000);
    isOver = false;
}
MediaCatalog::~MediaCatalog() { finish(); }
void MediaCatalog::finish() { isOver = true; pool.clear(); pool.waitForDone(5000); }
std::optional<QString> MediaCatalog::path(const MediaItem &i) const { return i.kind == MediaItem::Kind::Input ? std::nullopt : context->resolve(QUrl::fromLocalFile(i.path)); }
void MediaCatalog::want(const MediaItem &i)
{
    if (i.kind == MediaItem::Kind::Input || i.path.isEmpty() || asked.contains(i.path)) return;
    asked.insert(i.path);
    // Whether a file is there is known at once; a disk of the network may take its time, so this too happens elsewhere.
    pool.start([this, at = i.path, file = path(i), kind = i.kind] {
        if (isOver) return;
        const Info r = read(file, kind);
        QMetaObject::invokeMethod(this, [this, at, r] { if (known.contains(at) && known[at] == r) return; known[at] = r; emit changed(at); }, Qt::QueuedConnection);
    });
}
MediaCatalog::Info MediaCatalog::read(const std::optional<QString> &file, MediaItem::Kind kind)
{
    Info r;
    if (!file || !QFileInfo::exists(*file)) { r.problem = Problem::Missing; return r; }
    if (isForbidden(*file)) { r.problem = Problem::NoAccess; return r; }
    if (kind == MediaItem::Kind::Image) {
        QImageReader q(*file);
        q.setDecideFormatFromContent(true); q.setAutoTransform(true);
        QSizeF s = q.size();
        if (s.isEmpty()) { r.problem = Problem::Damaged; return r; }
        if (q.transformation() & QImageIOHandler::TransformationRotate90) s.transpose();
        r.size = s;
        return r;
    }
    const auto look = FileLook::at(*file, kind == MediaItem::Kind::Video);
    if (!look.ok) { r.problem = Problem::Damaged; return r; }
    r.duration = look.duration; r.size = look.size;
    return r;
}
void MediaCatalog::refresh(const QList<MediaItem> &items)
{
    for (const auto &i : items) {
        if (i.kind == MediaItem::Kind::Input) continue;
        const auto p = path(i);
        const bool missing = !p || !QFileInfo::exists(*p);
        const auto k = known.constFind(i.path);
        if (k == known.constEnd() || (k->problem == Problem::Missing) != missing || k->problem == Problem::NoAccess) { asked.remove(i.path); want(i); }
    }
}
QImage MediaCatalog::small(const QString &path, bool isVideo, double time, const QString &folder, const QString &key)
{
    for (const auto *e : {".jpg", ".png"}) if (QImage i(folder + u'/' + key + QLatin1String(e)); !i.isNull()) return i;
    QImage made;
    if (isVideo) made = FileLook::at(path, true, time).picture;
    else made = stills::load(path, 480);
    if (made.isNull()) return made;
    QDir().mkpath(folder);
    if (made.hasAlphaChannel()) made.save(folder + u'/' + key + QStringLiteral(".png"));
    else made.save(folder + u'/' + key + QStringLiteral(".jpg"), "JPG", 88);
    return made;
}
QImage MediaCatalog::thumbnail(const MediaItem &i, QObject *who, std::function<void(const QImage &)> done)
{
    const bool isVideo = i.kind == MediaItem::Kind::Video;
    if (!isVideo && i.kind != MediaItem::Kind::Image) return {};
    const auto p = path(i);
    if (!p) return {};
    const QFileInfo f(*p);
    const QString name = QStringLiteral("%1|%2|%3|%4").arg(*p).arg(f.lastModified().toSecsSinceEpoch()).arg(f.size()).arg(i.inPoint);
    const QString key = QString::fromLatin1(QCryptographicHash::hash(name.toUtf8(), QCryptographicHash::Sha256).first(16).toHex());
    if (const auto *hit = cache.object(key)) return *hit;
    pool.start([this, who = QPointer(who), p = *p, isVideo, time = i.inPoint, key, done = std::move(done)] {
        if (isOver) return;
        // Scrolled away meanwhile.
        if (!who) return;
        const QImage r = small(p, isVideo, time, folder, key);
        QMetaObject::invokeMethod(this, [this, who, key, r, done] { if (!r.isNull()) cache.insert(key, new QImage(r)); if (who) done(r); }, Qt::QueuedConnection);
    }, 1);
    return {};
}
QImage MediaCatalog::videoFrame(const QString &path, double start)
{
    // Asked from threads of all kinds; a player needs one of its own.
    QImage r;
    std::unique_ptr<QThread> t(QThread::create([&] { r = FileLook::at(path, true, start, 1920).picture; }));
    t->start(); t->wait();
    return r;
}

} // namespace amvon
