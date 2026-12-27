#include "SlideRenderer.h"
#include "Core/Workspace.h"
#include <QImageReader>
#include <QMimeData>
#include <QMutex>
#include <QPainter>

namespace amvon {

// First version: Render's owner completes it from SlideRenderer.swift (gradients, shadows, feather, line backgrounds, builds of effects).
SlideRenderer::SlideRenderer() { image = [](const ProMedia &m) { const auto u = m.url(); return u ? ImageCache::shared().image(files::standard(u->toLocalFile())) : QImage(); }; }
QImage SlideRenderer::draw(const ProSlide &slide, const QSize &pixels) const
{
    QImage i(pixels, QImage::Format_ARGB32_Premultiplied);
    i.fill(Qt::transparent);
    QPainter p(&i);
    draw(slide, &p, pixels);
    return i;
}
void SlideRenderer::draw(const ProSlide &slide, QPainter *p, const QSizeF &size) const
{
    p->save();
    p->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
    if (drawsBackground && slide.drawsBackground()) p->fillRect(QRectF({0, 0}, size), slide.background().color());
    const auto canvas = slide.size().size();
    const double k = qMin(size.width() / qMax(1.0, canvas.width()), size.height() / qMax(1.0, canvas.height()));
    p->translate((size.width() - canvas.width() * k) / 2, (size.height() - canvas.height() * k) / 2);
    p->scale(k, k);
    p->setClipRect(QRectF({0, 0}, canvas), Qt::IntersectClip);
    for (const auto &e : slide.elements()) if (isVisible(e)) draw(e, p, canvas);
    p->restore();
}
void SlideRenderer::draw(const ProElement &e, QPainter *p, const QSizeF &) const
{
    p->save();
    p->setOpacity(p->opacity() * e.opacity());
    const auto live = liveText ? liveText(e) : std::nullopt;
    const TextLayout l(e, live ? &*live : nullptr);
    p->setTransform(transform(e, l.frame), true);
    const auto outline = path(e, l.frame);
    if (e.fillEnabled()) {
        if (const auto c = e.fillColor()) p->fillPath(outline, c->color());
        else if (const auto g = fillGradient(e)) { QLinearGradient q(l.frame.topLeft(), l.frame.bottomLeft()); for (const auto &s : g->stops) q.setColorAt(qBound(0.0, s.position, 1.0), s.color.color()); p->fillPath(outline, q); }
        else if (const auto m = e.fillMedia(); m && image) { p->save(); p->setClipPath(outline, Qt::IntersectClip); drawPicture(p, image(*m), *m, l.frame); p->restore(); }
    }
    if (e.strokeEnabled()) p->strokePath(outline, QPen(e.strokeColor().color(), e.strokeWidth()));
    if (!l.text.isEmpty() && !(hidesText && hidesText(e))) l.draw(p);
    p->restore();
}
QTransform SlideRenderer::transform(const ProElement &e, const QRectF &f)
{
    QTransform t;
    const auto c = f.center();
    t.translate(c.x(), c.y()); t.rotate(e.rotation()); t.scale(flippedHorizontally(e) ? -1 : 1, flippedVertically(e) ? -1 : 1); t.translate(-c.x(), -c.y());
    return t;
}
QPainterPath SlideRenderer::path(const ProElement &e, const QRectF &f)
{
    const auto p = e.path();
    if (p.isEmpty()) { QPainterPath r; r.addRect(f); return r; }
    return path(p, isPathClosed(e), f);
}
QPainterPath SlideRenderer::path(const QList<ProPathPoint> &pts, bool closed, const QRectF &f)
{
    QPainterPath o;
    if (pts.isEmpty()) return o;
    const auto at = [&](double x, double y) { return QPointF(f.x() + x * f.width(), f.y() + y * f.height()); };
    o.moveTo(at(pts[0].x, pts[0].y));
    const auto to = [&](const ProPathPoint &a, const ProPathPoint &b) { if (a.isCurved() || b.isCurved()) o.cubicTo(at(a.outX, a.outY), at(b.inX, b.inY), at(b.x, b.y)); else o.lineTo(at(b.x, b.y)); };
    for (int i = 1; i < pts.size(); ++i) to(pts[i - 1], pts[i]);
    if (closed) { to(pts.last(), pts.first()); o.closeSubpath(); }
    return o;
}
void SlideRenderer::drawPicture(QPainter *p, const QImage &i, const ProMedia &m, const QRectF &f)
{
    if (i.isNull()) return;
    const auto s = scaling(m);
    QSizeF z = i.size();
    if (s == PictureScaling::Stretch) z = f.size(); else z.scale(f.size(), s == PictureScaling::Fill ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio);
    p->drawImage(QRectF(f.center() - QPointF(z.width() / 2, z.height() / 2), z), i);
}

struct ImageCache::Private { QMutex lock; QHash<QString, QImage> known; qint64 bytes = 0; };
ImageCache::ImageCache() : d(std::make_unique<Private>()) {}
ImageCache &ImageCache::shared() { static ImageCache c; return c; }
QImage ImageCache::image(const QString &path)
{
    if (path.isEmpty()) return {};
    { QMutexLocker l(&d->lock); if (const auto i = d->known.constFind(path); i != d->known.constEnd()) return *i; }
    QImageReader r(path);
    r.setAutoTransform(true);
    if (const auto s = r.size(); s.width() > 3840 || s.height() > 2160) r.setScaledSize(s.scaled(3840, 2160, Qt::KeepAspectRatio));
    QImage i = r.read();
    if (i.isNull() && videoFrame) i = videoFrame(path);
    if (!i.isNull()) i = i.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QMutexLocker l(&d->lock);
    if (d->bytes > (256ll << 20)) { d->known.clear(); d->bytes = 0; }
    d->bytes += i.sizeInBytes();
    d->known.insert(path, i);
    return i;
}

} // namespace amvon
