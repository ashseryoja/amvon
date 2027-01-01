#include "SlideRenderer.h"
#include "Blur.h"
#include "Core/MediaFiles.h"
#include "Core/Workspace.h"
#include <QConicalGradient>
#include <QLinearGradient>
#include <QPainter>
#include <QRadialGradient>
#include <cmath>
#include <numbers>

namespace amvon {
namespace {
/// Pixels per unit of a painter.
double scaleOf(const QPainter *p) { return std::sqrt(std::abs(p->deviceTransform().determinant())); }

/// Things drawn into a picture of their own first, because they are to be faded, cut out or to throw a shadow together.
class Layer {
public:
    /// `around`: what will be drawn, in the coordinates of `to`. `more`: pixels beyond what is visible, which a shadow may still show.
    Layer(QPainter *to, const QRectF &around, double more = 0)
    {
        const auto t = to->deviceTransform();
        QRectF seen(0, 0, to->device()->width(), to->device()->height());
        if (to->hasClipping()) seen &= t.mapRect(to->clipBoundingRect());
        const auto r = (t.mapRect(around).adjusted(-1, -1, 1, 1) & seen.adjusted(-more, -more, more, more)).toAlignedRect();
        if (r.isEmpty()) return;
        at = r.topLeft();
        image = QImage(r.size(), QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        painter.begin(&image);
        painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
        painter.setWorldTransform(t * QTransform::fromTranslate(-at.x(), -at.y()));
    }
    bool isEmpty() const { return image.isNull(); }
    void put(QPainter *to, double opacity = 1, QPainter::CompositionMode mode = QPainter::CompositionMode_SourceOver)
    {
        if (isEmpty()) return;
        if (painter.isActive()) painter.end();
        place(to, image, at, opacity, mode);
    }
    /// A picture onto the pixels of the painter, whatever turns and scales it.
    static void place(QPainter *to, const QImage &i, const QPointF &at, double opacity = 1, QPainter::CompositionMode mode = QPainter::CompositionMode_SourceOver, double scale = 1)
    {
        to->save();
        to->setWorldTransform(QTransform::fromScale(scale, scale) * QTransform::fromTranslate(at.x(), at.y()) * (to->worldTransform().inverted() * to->deviceTransform()).inverted());
        if (opacity < 1) to->setOpacity(to->opacity() * opacity);
        if (mode != QPainter::CompositionMode_SourceOver) to->setCompositionMode(mode);
        to->setRenderHint(QPainter::SmoothPixmapTransform, scale != 1 || at != QPointF(at.toPoint()));
        to->drawImage(QPointF(), i);
        to->restore();
    }
    QImage image;
    QPoint at;
    QPainter painter;
};

/// Runs `body` as one picture that throws a single shadow.
template<class Body> void shadowed(const std::optional<ProShadow> &s, QPainter *p, const QRectF &around, Body body)
{
    if (!s || s->opacity <= 0) { body(p); return; }
    const double k = scaleOf(p), a = s->angle * std::numbers::pi / 180, sigma = qMax(0.0, s->blur * k / 2), dx = std::cos(a) * s->offset * k, dy = -std::sin(a) * s->offset * k;
    Layer l(p, around, sigma * 3 + std::abs(s->offset * k) + 1);
    if (l.isEmpty()) return;
    body(&l.painter);
    l.painter.end();
    // The softer it is, the fewer pixels it needs.
    const int by = qBound(1, int(sigma / 3), 16), more = int(std::ceil(sigma * 3 / by)) + 1;
    auto shade = blur::Plane::alpha(l.image).reduced(by, more);
    blur::gauss(shade, sigma / by);
    QColor c = s->color.color();
    c.setAlphaF(float(qBound(0.0, s->opacity, 1.0)));
    Layer::place(p, shade.tinted(c), QPointF(l.at.x() + dx - more * by, l.at.y() + dy - more * by), 1, QPainter::CompositionMode_SourceOver, by);
    l.put(p);
}

/// `f` is what the gradient spans.
QBrush brush(const ProGradient &g, const QRectF &f)
{
    auto stops = g.stops;
    std::stable_sort(stops.begin(), stops.end(), [](const auto &a, const auto &b) { return a.position < b.position; });
    if (stops.isEmpty()) return Qt::NoBrush;
    // The blend point moves the middle colour between two stops.
    QList<std::pair<double, QColor>> places;
    const auto mid = [](double a, double b) { return (a + b) / 2; };
    for (int i = 0; i < stops.size(); ++i) {
        const auto &s = stops[i];
        places.append({s.position, s.color.color()});
        if (i + 1 < stops.size() && std::abs(s.blend - 0.5) > 0.001) {
            const auto &n = stops[i + 1];
            places.append({s.position + (n.position - s.position) * qBound(0.0, s.blend, 1.0), ProColor(mid(s.color.r, n.color.r), mid(s.color.g, n.color.g), mid(s.color.b, n.color.b), mid(s.color.a, n.color.a)).color()});
        }
    }
    const double a = g.angle * std::numbers::pi / 180, length = g.length > 0 ? g.length : 1;
    const auto c = f.center();
    const bool isAngle = g.kind == ProGradient::Kind::Angle;
    QGradientStops list;
    double last = -1;
    if (isAngle) std::reverse(places.begin(), places.end());
    for (const auto &[at, color] : std::as_const(places)) {
        // Two colours at one place are a hard edge, which Qt only knows as two places close together.
        const double x = qMin(1.0, qMax(qBound(0.0, isAngle ? 1 - at : at, 1.0), last < 0 ? 0 : last + 1e-5));
        if (x <= last) { list.last().second = color; continue; }
        list.append({x, color});
        last = x;
    }
    const auto set = [&](QGradient &q) { q.setInterpolationMode(QGradient::ComponentInterpolation); q.setStops(list); return QBrush(q); };
    if (g.kind == ProGradient::Kind::Radial) { QRadialGradient q(c, std::hypot(f.width(), f.height()) / 2 * length); return set(q); }
    if (isAngle) { QConicalGradient q(c, g.angle); return set(q); }
    const double d = (std::abs(std::cos(a)) * f.width() + std::abs(std::sin(a)) * f.height()) / 2 * length;
    const QPointF way(std::cos(a) * d, -std::sin(a) * d);
    QLinearGradient q(c - way, c + way);
    return set(q);
}

QPainterPath linePath(const ProLineBackground &b, const TextLayout *layout, const QRectF &f)
{
    QPainterPath o;
    o.setFillRule(Qt::WindingFill);
    if (!layout) return o;
    const auto all = layout->wordsRect();
    for (const auto &l : layout->lines()) {
        if (QStringView(layout->text.text).mid(l.from, l.length).trimmed().isEmpty()) continue;
        auto r = l.rect;
        if (b.style == ProLineBackground::Style::FullWidth) r = QRectF(f.x(), r.y(), f.width(), r.height());
        if (b.style == ProLineBackground::Style::LongestLine) r = QRectF(all.x(), r.y(), all.width(), r.height());
        r.adjust(-b.addedWidth / 2, -b.addedHeight / 2, b.addedWidth / 2, b.addedHeight / 2);
        if (r.width() > 0 && r.height() > 0) o.addRect(r.translated(b.shiftX, b.shiftY));
    }
    return o;
}
/// The outline as a soft picture, and where it goes.
std::optional<std::pair<QImage, QRectF>> featherMask(const ProFeather &s, const QPainterPath &path, const QRectF &box, double k)
{
    using S = ProFeather::Style;
    const double soft = qMin(1.0, s.radius) * qMin(box.width(), box.height()) / 2;
    if (soft * k <= 0.5) return std::nullopt;
    const auto r = s.style == S::Inside ? box : box.adjusted(-soft - 1, -soft - 1, soft + 1, soft + 1);
    const double q = qMin(k, 2048 / qMax(r.width(), r.height())); // blurred edges need no more detail
    const int w = qMax(1, qRound(r.width() * q)), h = qMax(1, qRound(r.height() * q));
    QImage i(w, h, QImage::Format_ARGB32_Premultiplied);
    i.fill(Qt::transparent);
    QPainter p(&i);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(w / r.width(), h / r.height()); p.translate(-r.x(), -r.y());
    p.fillPath(path, Qt::white);
    if (s.style != S::Center) {
        if (s.style == S::Inside) p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
        QPen pen(Qt::white, soft, Qt::SolidLine, Qt::FlatCap, Qt::SvgMiterJoin);
        pen.setMiterLimit(10);
        p.strokePath(path, pen);
    }
    p.end();
    const int size = int(qMax(3.0, qMin(double(qMin(w, h)), std::round(soft * q)))) | 1;
    auto plane = blur::Plane::alpha(i);
    blur::tent(plane, (size + 1) / 2, s.style != S::Inside);
    return std::pair(plane.tinted(Qt::white), r);
}
/// Whether an area is a rectangle that stands straight and ends between two pixels, so that a plain clip cuts it cleanly.
bool isEven(const QPainter *p, const QPainterPath &area)
{
    const auto t = p->deviceTransform();
    const auto b = area.boundingRect();
    if (t.isRotating() || !area.contains(b.adjusted(1e-3, 1e-3, -1e-3, -1e-3))) return false;
    const auto r = t.mapRect(b);
    const auto off = [](double v) { return std::abs(v - std::round(v)) > 0.02; };
    return !off(r.left()) && !off(r.top()) && !off(r.right()) && !off(r.bottom());
}
}

SlideRenderer::SlideRenderer() { image = [](const ProMedia &m) { const auto u = m.url(); return u ? ImageCache::shared().image(files::standard(u->toLocalFile()), mediafiles::start(m)) : QImage(); }; }
QImage SlideRenderer::draw(const ProSlide &slide, const QSize &pixels) const
{
    QImage i(pixels.expandedTo({1, 1}), QImage::Format_ARGB32_Premultiplied);
    i.fill(Qt::transparent);
    QPainter p(&i);
    draw(slide, &p, i.size());
    return i;
}
void SlideRenderer::draw(const ProSlide &slide, QPainter *p, const QSizeF &size) const
{
    const auto canvas = slide.size().size();
    if (canvas.width() <= 0 || canvas.height() <= 0) return;
    p->save();
    p->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
    p->setClipRect(QRectF({0, 0}, size), Qt::IntersectClip);
    if (drawsBackground && slide.drawsBackground()) p->fillRect(QRectF({0, 0}, size), slide.background().color());
    const double k = qMin(size.width() / canvas.width(), size.height() / canvas.height());
    p->translate((size.width() - canvas.width() * k) / 2, (size.height() - canvas.height() * k) / 2);
    p->scale(k, k);
    for (const auto &e : slide.elements()) if (!isVisible || isVisible(e)) draw(e, p, canvas);
    p->restore();
}
void SlideRenderer::draw(const ProElement &e, QPainter *p, const QSizeF &canvas) const
{
    if (e.opacity() <= 0) return;
    std::optional<TextLayout> layout;
    if (e.rtf()) { const auto live = liveText ? liveText(e) : std::nullopt; layout.emplace(e, live ? &*live : nullptr); }
    const auto f = layout ? layout->frame : QRectF(e.frame().x, e.frame().y, e.frame().width, e.frame().height);
    if (!(std::abs(f.width()) < 1e6 && std::abs(f.height()) < 1e6 && std::abs(f.x()) < 1e7 && std::abs(f.y()) < 1e7)) return;
    p->save();
    p->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
    p->setWorldTransform(transform(e, f), true);

    const bool hasWords = layout && !layout->text.isEmpty() && !(hidesText && hidesText(e));
    const auto lines = lineBackground(e);
    const bool fills = e.fillEnabled(), strokes = e.strokeEnabled() && e.strokeWidth() > 0;
    QPainterPath outline;
    if (fills || strokes) outline = lines.isEnabled ? linePath(lines, layout ? &*layout : nullptr, f) : path(e, f);
    outline.setFillRule(Qt::WindingFill);

    // Everything this object may paint, without shadows.
    QRectF shapeRect, wordsRect;
    if (!outline.isEmpty()) {
        const double edge = (strokes ? e.strokeWidth() * 5 : 0) + (feather(e).isEnabled ? qMin(f.width(), f.height()) / 2 + 1 : 0);
        shapeRect = outline.boundingRect().adjusted(-edge, -edge, edge, edge);
    }
    if (hasWords) {
        // Letters may stand out of their line, by swashes, accents, outlines and small line heights.
        double most = 0;
        for (const auto &r : layout->text.runs) most = qMax(most, r.style.character.size * (1 + std::abs(r.style.character.strokeWidth) / 50 + std::abs(r.style.character.superscript)) + std::abs(r.style.character.baseline));
        for (const auto &l : layout->lines()) wordsRect = wordsRect.isNull() ? l.rect : wordsRect.united(l.rect);
        wordsRect.adjust(-most, -most, most, most);
    }

    const auto shape = [&](QPainter *to) {
        const auto g = fills ? fillGradient(e) : std::nullopt;
        const auto m = fills && !g ? e.fillMedia() : std::nullopt;
        const auto c = fills && !g && !m ? e.fillColor() : std::nullopt;
        const auto soft = feather(e);
        auto area = outline;
        auto box = lines.isEnabled ? outline.boundingRect() : f;
        const auto mask = soft.isEnabled && soft.radius > 0 ? featherMask(soft, outline, box, scaleOf(to)) : std::nullopt;
        if (mask && soft.style != ProFeather::Style::Inside) { area = QPainterPath(); area.addRect(mask->second); box = mask->second; }
        const auto fill = [&](QPainter *q) {
            if (g) q->fillPath(area, brush(*g, box));
            else if (c) q->fillPath(area, c->color());
            else if (m && image) if (const auto i = image(*m); !i.isNull()) {
                if (isEven(q, area)) { q->save(); q->setClipPath(area, Qt::IntersectClip); drawPicture(q, i, *m, f); q->restore(); }
                else {
                    Layer cut(q, area.boundingRect());
                    if (!cut.isEmpty()) {
                        drawPicture(&cut.painter, i, *m, f);
                        Layer stencil(&cut.painter, area.boundingRect());
                        stencil.painter.fillPath(area, Qt::white);
                        cut.painter.setCompositionMode(QPainter::CompositionMode_DestinationIn);
                        stencil.put(&cut.painter, 1, QPainter::CompositionMode_DestinationIn);
                        cut.put(q);
                    }
                }
            }
        };
        const auto edge = [&](QPainter *q) {
            if (strokes) {
                const double w = e.strokeWidth();
                QPen pen(e.strokeColor().color(), w, Qt::SolidLine, Qt::FlatCap, Qt::SvgMiterJoin);
                pen.setMiterLimit(10);
                if (auto d = strokeDashes(e); !d.isEmpty()) { if (d.size() % 2) d += d; for (auto &v : d) v /= w; pen.setDashPattern(d); }
                q->strokePath(outline, pen);
            }
        };
        if (!mask) { fill(to); edge(to); return; }
        // The mask covers its own rectangle; what lies outside is cut off. Fill and outline are cut one by one, so the fill shows through the soft part of the outline.
        const auto cut = [&](auto draw) {
            Layer l(to, shapeRect);
            if (l.isEmpty()) return;
            draw(&l.painter);
            QImage sheet(l.image.size(), QImage::Format_ARGB32_Premultiplied);
            sheet.fill(Qt::transparent);
            { QPainter s(&sheet); s.setRenderHint(QPainter::SmoothPixmapTransform); s.setWorldTransform(l.painter.worldTransform()); s.drawImage(mask->second, mask->first); }
            l.painter.resetTransform();
            l.painter.setCompositionMode(QPainter::CompositionMode_DestinationIn);
            l.painter.drawImage(0, 0, sheet);
            l.put(to);
        };
        cut(fill);
        if (strokes) cut(edge);
    };

    const auto words = [&](QPainter *to) {
        const auto &l = *layout;
        to->save();
        // Words that do not fit are cut at the top and bottom of the box; scrolled ones at its sides as well.
        if (scroller(e).isEnabled) to->setClipRect(l.frame, Qt::IntersectClip);
        else if (l.height > l.area.height() + 1) to->setClipRect(QRectF(qMin(l.frame.x(), wordsRect.x()) - 200, l.frame.y(), qMax(l.frame.width(), wordsRect.width()) + 400, l.frame.height()), Qt::IntersectClip);
        const auto shadow = e.textShadowEnabled() ? std::optional(e.textShadow()) : std::nullopt;
        QList<TextFill> own;
        for (const auto &r : l.text.runs) if (const auto &t = r.style.character.fill; t && t->kind != TextFill::Kind::Other && !own.contains(*t)) own.append(*t);
        if (own.isEmpty()) shadowed(shadow, to, wordsRect, [&](QPainter *q) { l.draw(q); });
        else {
            shadowed(shadow, to, wordsRect, [&](QPainter *q) {
                for (const auto &t : std::as_const(own)) {
                    if (t.kind == TextFill::Kind::CutOut) continue;
                    Layer s(q, wordsRect);
                    if (s.isEmpty()) continue;
                    l.drawStencil(&s.painter, t);
                    s.painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
                    if (t.kind == TextFill::Kind::Gradient) {
                        if (const auto span = t.acrossSlide ? QRectF({0, 0}, canvas) : l.wordsRect(); !span.isNull()) s.painter.fillRect(wordsRect.adjusted(-2, -2, 2, 2), brush(t.gradient, span));
                    } else if (const auto m = WireMessage::parse(t.data); m && image) {
                        const ProMedia picture(*m);
                        if (const auto i = image(picture); !i.isNull()) drawPicture(&s.painter, i, picture, l.frame);
                    }
                    s.put(q);
                }
                l.drawRest(q);
            });
            for (const auto &t : std::as_const(own)) if (t.kind == TextFill::Kind::CutOut) { Layer s(to, wordsRect); if (!s.isEmpty()) { l.drawStencil(&s.painter, t); s.put(to, 1, QPainter::CompositionMode_DestinationOut); } }
        }
        to->restore();
    };

    const auto all = [&](QPainter *to) {
        if (!outline.isEmpty()) shadowed(e.shadowEnabled() ? std::optional(e.shadow()) : std::nullopt, to, shapeRect, shape);
        if (hasWords) words(to);
    };
    const bool cutsOut = layout && !layout->text.isEmpty() && layout->text.runs.first().style.character.fill && layout->text.runs.first().style.character.fill->kind == TextFill::Kind::CutOut;
    if (e.opacity() < 1 || cutsOut) {
        QRectF around = shapeRect.isNull() ? wordsRect : wordsRect.isNull() ? shapeRect : shapeRect.united(wordsRect);
        const auto reach = [](const ProShadow &s) { return s.blur * 1.5 + std::abs(s.offset) + 1; };
        const double more = qMax(e.shadowEnabled() ? reach(e.shadow()) : 0, e.textShadowEnabled() ? reach(e.textShadow()) : 0);
        Layer l(p, around.adjusted(-more, -more, more, more));
        if (!l.isEmpty()) { all(&l.painter); l.put(p, qMin(1.0, e.opacity())); }
    } else all(p);
    p->restore();
}
QTransform SlideRenderer::transform(const ProElement &e, const QRectF &f)
{
    const bool h = flippedHorizontally(e), v = flippedVertically(e);
    QTransform t;
    if (e.rotation() == 0 && !h && !v) return t;
    const auto c = f.center();
    t.translate(c.x(), c.y()); t.rotate(e.rotation()); t.scale(h ? -1 : 1, v ? -1 : 1); t.translate(-c.x(), -c.y());
    return t;
}
QPainterPath SlideRenderer::path(const ProElement &e, const QRectF &f)
{
    const auto s = shape(e);
    auto points = e.path();
    if (s.kind == ProShape::Kind::Rounded) if (const auto o = s.outline(f.width(), f.height())) points = *o;
    if (points.size() > 1) return path(points, isPathClosed(e), f);
    QPainterPath o;
    if (s.kind == ProShape::Kind::Ellipse) o.addEllipse(f); else o.addRect(f);
    return o;
}
QPainterPath SlideRenderer::path(const QList<ProPathPoint> &pts, bool closed, const QRectF &f)
{
    QPainterPath o;
    o.setFillRule(Qt::WindingFill);
    if (pts.isEmpty()) return o;
    const auto at = [&](double x, double y) { return QPointF(f.x() + x * f.width(), f.y() + y * f.height()); };
    o.moveTo(at(pts[0].x, pts[0].y));
    const auto to = [&](const ProPathPoint &a, const ProPathPoint &b) {
        if (a.outX == a.x && a.outY == a.y && b.inX == b.x && b.inY == b.y) o.lineTo(at(b.x, b.y)); else o.cubicTo(at(a.outX, a.outY), at(b.inX, b.inY), at(b.x, b.y));
    };
    for (int i = 1; i < pts.size(); ++i) to(pts[i - 1], pts[i]);
    if (closed && pts.size() > 1) { to(pts.last(), pts.first()); o.closeSubpath(); }
    return o;
}
void SlideRenderer::drawPicture(QPainter *p, const QImage &source, const ProMedia &m, const QRectF &f)
{
    if (source.isNull() || f.isEmpty()) return;
    QRectF part(0, 0, source.width(), source.height());
    if (const auto c = crop(m); c && c->left + c->right < 1 && c->top + c->bottom < 1) {
        const auto r = QRectF(c->left * part.width(), c->top * part.height(), (1 - c->left - c->right) * part.width(), (1 - c->top - c->bottom) * part.height()).toAlignedRect().intersected(source.rect());
        if (!r.isEmpty()) part = r;
    }
    const int turn = turns(m);
    const bool isTurned = turn == 90 || turn == 270;
    const double iw = isTurned ? part.height() : part.width(), ih = isTurned ? part.width() : part.height();
    const auto put = [&](const QImage &i, const QRectF &from, PictureScaling s, int align) {
        QRectF r = f;
        if (s != PictureScaling::Stretch) {
            const double k = s == PictureScaling::Fill ? qMax(f.width() / iw, f.height() / ih) : qMin(f.width() / iw, f.height() / ih), w = iw * k, h = ih * k;
            const double x = align == 1 || align == 7 || align == 8 ? f.left() : align >= 3 && align <= 5 ? f.right() - w : f.center().x() - w / 2;
            const double y = align >= 1 && align <= 3 ? f.top() : align >= 5 && align <= 7 ? f.bottom() - h : f.center().y() - h / 2;
            r = QRectF(x, y, w, h);
        }
        const double w = isTurned ? r.height() : r.width(), h = isTurned ? r.width() : r.height();
        p->save();
        p->setRenderHint(QPainter::SmoothPixmapTransform);
        p->translate(r.center()); p->rotate(turn); p->scale(flippedHorizontally(m) ? -1 : 1, flippedVertically(m) ? -1 : 1);
        // Made much smaller in one step a picture would flicker with single pixels.
        const double k = scaleOf(p) * qMax(w / qMax(1.0, from.width()), h / qMax(1.0, from.height()));
        const auto lesser = ImageCache::shared().reduced(i, k);
        const double q = double(lesser.width()) / i.width(), v = double(lesser.height()) / i.height();
        p->drawImage(QRectF(-w / 2, -h / 2, w, h), lesser, QRectF(from.x() * q, from.y() * v, from.width() * q, from.height() * v));
        p->restore();
    };
    if (blursEdges(m) && scaling(m) == PictureScaling::Fit) {
        // Reduced to a few pixels and drawn large it is a smooth blur.
        const auto cut = source.copy(part.toRect());
        const double k = 24.0 / qMax(1, qMax(cut.width(), cut.height()));
        const QSize few(qMax(2, int(cut.width() * k)), qMax(2, int(cut.height() * k)));
        const auto soft = blur::smooth(ImageCache::shared().reduced(cut, k).scaled(few, Qt::IgnoreAspectRatio, Qt::SmoothTransformation), few * 12);
        p->save();
        p->setClipRect(f, Qt::IntersectClip);
        put(soft, soft.rect(), PictureScaling::Fill, 0);
        p->restore();
    }
    put(source, part, scaling(m), alignment(m));
}

} // namespace amvon
