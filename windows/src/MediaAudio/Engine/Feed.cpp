#include "Feed.h"
#include "Sound.h"
#include <QColorSpace>
#include <QImageReader>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QSGImageNode>

namespace amvon {

void SurfaceFeed::update(const MediaItem &i)
{
    if (i.scaling == item.scaling && i.options == item.options) { item = i; return; }
    item = i;
    emit lookChanged();
}
void SurfaceFeed::push(int slot, const QVideoFrame &f)
{
    if (!f.isValid()) return;
    {
        std::lock_guard l(m);
        last[slot] = f;
        ++count;
        for (auto *s : sinks[slot]) s->setVideoFrame(f);
    }
    if (!has.exchange(true)) QMetaObject::invokeMethod(this, [this] { before.reset(); emit pictureCame(); }, Qt::QueuedConnection);
}
void SurfaceFeed::setStill(const QImage &i)
{
    still_ = i;
    emit stillChanged();
    setSize(i.size());
    if (!has.exchange(true)) { before.reset(); emit pictureCame(); }
}
void SurfaceFeed::hold(const std::shared_ptr<SurfaceFeed> &p)
{
    // Not a chain: what is held must be a picture itself.
    const auto q = p && !p->has ? p->before : p;
    if (has || !q || q.get() == this || !q->has) return;
    before = q;
}
void SurfaceFeed::setTop(int slot, double seconds)
{
    if (slot == top_ && seconds <= 0 && dissolve_ <= 0) return;
    top_ = slot; dissolve_ = std::max(0.0, seconds); since = hostNow();
    emit blendChanged();
}
qreal SurfaceFeed::blendNow() const { return dissolve_ <= 0 ? 1 : std::clamp((hostNow() - since) / dissolve_, 0.0, 1.0); }
void SurfaceFeed::attach(int slot, QVideoSink *sink)
{
    std::lock_guard l(m);
    if (sinks[slot].contains(sink)) return;
    sinks[slot].append(sink);
    if (last[slot].isValid()) sink->setVideoFrame(last[slot]);
}
void SurfaceFeed::detach(QVideoSink *sink) { std::lock_guard l(m); for (auto &s : sinks) s.removeAll(sink); }
QImage SurfaceFeed::shown() const
{
    if (!still_.isNull()) return still_;
    QVideoFrame f;
    { std::lock_guard l(m); f = last[top_]; if (!f.isValid()) f = last[1 - top_]; }
    return f.isValid() ? f.toImage() : QImage();
}

SurfaceItem::~SurfaceItem() { if (feed_) for (auto *s : own) feed_->detach(s); }
void SurfaceItem::attach(int slot, QVideoSink *sink)
{
    if (!feed_ || !sink || own.contains(sink)) return;
    own.append(sink);
    connect(sink, &QObject::destroyed, this, [this](QObject *o) { auto *s = static_cast<QVideoSink *>(o); own.removeAll(s); if (feed_) feed_->detach(s); });
    feed_->attach(slot, sink);
}
QQuickItem *SurfaceItem::make(const std::shared_ptr<SurfaceFeed> &f, QQuickItem *parent)
{
    QQmlEngine *e = parent ? qmlEngine(parent) : nullptr;
    if (!e) e = qobject_cast<QQmlEngine *>(AppContext::instance()->property("engine").value<QObject *>());
    // Outside the app, in tests, there may be none.
    static QPointer<QQmlEngine> own;
    if (!e) { if (!own) own = new QQmlEngine(qApp); e = own; }
    static const QUrl url(QStringLiteral("qrc:/qt/qml/Amvon/MediaAudio/Surface.qml"));
    auto *c = new QQmlComponent(e, url);
    auto *item = qobject_cast<SurfaceItem *>(c->beginCreate(e->rootContext()));
    if (!item) { for (const auto &x : c->errors()) qWarning().noquote() << x.toString(); delete c; return nullptr; }
    item->setFeed(f);
    if (parent) { item->setParentItem(parent); item->setParent(parent); }
    c->completeCreate();
    c->setParent(item);
    QJSEngine::setObjectOwnership(item, QJSEngine::CppOwnership);
    if (!f->hasPicture() && f->held()) {
        // What was there before stays on top until the first picture has come.
        if (auto *old = make(f->held(), item)) {
            old->setZ(1);
            connect(f.get(), &SurfaceFeed::pictureCame, old, [old] { QTimer::singleShot(50, old, [old] { old->deleteLater(); }); });
        }
    }
    return item;
}

QSGNode *StillView::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *n = static_cast<QSGImageNode *>(old);
    if (picture.isNull() || width() <= 0 || height() <= 0) { delete n; return nullptr; }
    if (!n) { n = window()->createImageNode(); n->setOwnsTexture(true); isNew = true; }
    if (isNew) {
        auto *t = window()->createTextureFromImage(picture, picture.width() * picture.height() < 4'000 ? QQuickWindow::TextureHasAlphaChannel : QQuickWindow::CreateTextureOptions(QQuickWindow::TextureHasMipmaps | (picture.hasAlphaChannel() ? QQuickWindow::TextureHasAlphaChannel : QQuickWindow::TextureIsOpaque)));
        n->setTexture(t);
        n->setFiltering(QSGTexture::Linear); n->setMipmapFiltering(QSGTexture::Linear);
        isNew = false;
    }
    n->setRect(boundingRect());
    return n;
}

QImage stills::load(const QString &path, int side)
{
    // A photo of a camera may be larger than Qt expects by default.
    QImageReader::setAllocationLimit(1024);
    QImageReader r(path);
    r.setAutoTransform(true);
    r.setDecideFormatFromContent(true);
    const QSize s = r.size();
    if (s.isValid() && std::max(s.width(), s.height()) > side) r.setScaledSize(s.scaled(side, side, Qt::KeepAspectRatio));
    QImage i = r.read();
    if (i.isNull()) return i;
    if (i.colorSpace().isValid() && i.colorSpace() != QColorSpace(QColorSpace::SRgb)) i.convertToColorSpace(QColorSpace(QColorSpace::SRgb));
    // The form graphics chips take as it is, so that no window has to convert it again.
    return i.convertToFormat(i.hasAlphaChannel() ? QImage::Format_RGBA8888_Premultiplied : QImage::Format_RGBX8888);
}
stills::Animation stills::animation(const QString &path)
{
    Animation a;
    QImageReader r(path);
    r.setDecideFormatFromContent(true);
    if (!r.supportsAnimation() || r.imageCount() == 1) return a;
    qint64 bytes = 0;
    QImage i;
    while (r.read(&i)) {
        i = i.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
        bytes += i.sizeInBytes();
        if (bytes > 300'000'000) return {};
        a.frames.append(i);
        const int d = r.nextImageDelay();
        // Browsers show frames without a time for a tenth of a second, and people expect that.
        a.delays.append(d < 20 ? 100 : d);
    }
    if (a.frames.size() < 2) return {};
    return a;
}

} // namespace amvon
