#include "Geometry.h"
#include <QPainterPathStroker>
#include <cmath>
#include <limits>

namespace amvon::editor {

const QList<Handle> &Handle::all()
{
    static const QList<Handle> l{{-1, -1}, {0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}};
    return l;
}
QPointF turned(const QPointF &p, double degrees) { return QTransform().rotate(degrees).map(p); }
double distance(const QPointF &a, const QPointF &b) { return std::hypot(a.x() - b.x(), a.y() - b.y()); }
/// Halves away from zero, as `rounded()` does on the Mac.
double rounded(double v) { return std::round(v); }
QString number(double v)
{
    const double r = rounded(v * 10) / 10;
    return r == rounded(r) ? QString::number(qint64(r)) : QString::number(r, 'f', 1);
}

namespace geometry {
QRectF resize(const QRectF &f, double rotation, const Handle &h, const QPointF &p, bool keepsRatio, bool fromCenter)
{
    const QPointF c = f.center(), q = turned(p - c, -rotation);
    const double w = qMax(f.width(), 1.0), t = qMax(f.height(), 1.0);
    double x0 = -w / 2, x1 = w / 2, y0 = -t / 2, y1 = t / 2;
    if (h.dx > 0) x1 = q.x(); else if (h.dx < 0) x0 = q.x();
    if (h.dy > 0) y1 = q.y(); else if (h.dy < 0) y0 = q.y();
    if (fromCenter) {
        if (h.dx) { const double half = qMax(0.5, h.dx * q.x()); x0 = -half; x1 = half; }
        if (h.dy) { const double half = qMax(0.5, h.dy * q.y()); y0 = -half; y1 = half; }
    }
    double nw = qMax(1.0, x1 - x0), nh = qMax(1.0, y1 - y0);
    if (keepsRatio) {
        const double k = h.dx && h.dy ? qMax(nw / w, nh / t) : h.dx ? nw / w : nh / t;
        nw = qMax(1.0, w * k); nh = qMax(1.0, t * k);
        if (!h.dx) { x0 = -nw / 2; x1 = nw / 2; }
        if (!h.dy) { y0 = -nh / 2; y1 = nh / 2; }
    }
    if (fromCenter) { x0 = -nw / 2; x1 = nw / 2; y0 = -nh / 2; y1 = nh / 2; }
    else {
        if (h.dx < 0) x0 = x1 - nw; else x1 = x0 + nw;
        if (h.dy < 0) y0 = y1 - nh; else y1 = y0 + nh;
    }
    const QPointF m = turned({(x0 + x1) / 2, (y0 + y1) / 2}, rotation) + c;
    return {m.x() - nw / 2, m.y() - nh / 2, nw, nh};
}
QRectF rescale(const QRectF &f, const QRectF &a, const QRectF &b)
{
    const double kx = b.width() / qMax(a.width(), 0.001), ky = b.height() / qMax(a.height(), 0.001);
    return {b.x() + (f.x() - a.x()) * kx, b.y() + (f.y() - a.y()) * ky, qMax(1.0, f.width() * kx), qMax(1.0, f.height() * ky)};
}
Snap snap(const QList<double> &edges, const QList<double> &targets, const std::optional<double> &grid, double d)
{
    double best = std::numeric_limits<double>::infinity();
    std::optional<double> line;
    for (const double e : edges) for (const double t : targets) if (std::abs(t - e) <= d && std::abs(t - e) < std::abs(best)) { best = t - e; line = t; }
    if (line) return {best, line};
    if (grid && *grid > 0 && !edges.isEmpty()) {
        const double e = edges.first(), t = rounded(e / *grid) * *grid;
        if (std::abs(t - e) <= qMax(d, *grid / 2)) return {t - e, std::nullopt};
    }
    return {};
}
static QList<QPointF> thin(const QList<QPointF> &p, double tolerance)
{
    if (p.size() < 3) return p;
    const QPointF a = p.first(), b = p.last();
    const double len = qMax(distance(a, b), 1e-6);
    double away = 0;
    qsizetype at = 0;
    for (qsizetype i = 0; i < p.size(); ++i) {
        const QPointF q = p[i];
        const double d = distance(a, b) < 1e-6 ? distance(q, a) : std::abs((b.x() - a.x()) * (a.y() - q.y()) - (a.x() - q.x()) * (b.y() - a.y())) / len;
        if (d > away) { away = d; at = i; }
    }
    if (away <= tolerance) return {a, b};
    auto head = thin(p.first(at + 1), tolerance);
    head.removeLast();
    return head + thin(p.sliced(at), tolerance);
}
QList<ProPathPoint> smooth(const QList<QPointF> &raw, double tolerance, bool closed)
{
    auto p = thin(raw, tolerance);
    if (closed && p.size() > 3 && distance(p.first(), p.last()) < tolerance * 8) p.removeLast();
    QList<ProPathPoint> out;
    const auto n = p.size();
    for (qsizetype i = 0; i < n; ++i) {
        const QPointF c = p[i];
        if (n < 3) { out.append(corner(c.x(), c.y())); continue; }
        const QPointF before = closed ? p[(i - 1 + n) % n] : p[qMax<qsizetype>(0, i - 1)], after = closed ? p[(i + 1) % n] : p[qMin(n - 1, i + 1)], d = after - before;
        const double len = qMax(std::hypot(d.x(), d.y()), 1e-6), a = distance(c, before) / 3, b = distance(c, after) / 3;
        const QPointF u = d / len;
        out.append({c.x(), c.y(), c.x() - u.x() * a, c.y() - u.y() * a, c.x() + u.x() * b, c.y() + u.y() * b});
    }
    return out;
}
} // namespace geometry

ProPathPoint corner(double x, double y) { return {x, y, x, y, x, y}; }
QRectF rectOf(const ProElement &e) { return e.frame().rect(); }
QTransform placed(const ProElement &e) { return SlideRenderer::transform(e, rectOf(e)); }
QRectF boundsOf(const ProElement &e) { return placed(e).mapRect(rectOf(e)); }
QRectF boundsOf(const QList<ProElement> &list)
{
    QRectF box;
    bool any = false;
    for (const auto &e : list) { const auto b = boundsOf(e); box = any ? box.united(b) : b; any = true; }
    return box;
}
QPointF onSlide(const ProElement &e, double x, double y) { const auto f = e.frame(); return placed(e).map(QPointF(f.x + x * f.width, f.y + y * f.height)); }
QPointF inOutline(const ProElement &e, const QPointF &p)
{
    const auto f = e.frame();
    const QPointF q = placed(e).inverted().map(p);
    return {(q.x() - f.x) / qMax(f.width, 0.001), (q.y() - f.y) / qMax(f.height, 0.001)};
}
bool isLine(const ProElement &e)
{
    if (shape(e).kind != ProShape::Kind::Custom || isPathClosed(e)) return false;
    const auto p = e.path();
    return p.size() == 2 && !p[0].isCurved() && !p[1].isCurved();
}
void setLine(ProElement &e, const QPointF &a, const QPointF &b)
{
    const double dx = std::abs(b.x() - a.x()), dy = std::abs(b.y() - a.y()), w = qMax(1.0, dx), h = qMax(1.0, dy);
    const double x = dx < 1 ? a.x() - 0.5 : qMin(a.x(), b.x()), y = dy < 1 ? a.y() - 0.5 : qMin(a.y(), b.y());
    e.setRotation(0);
    setFlipped(e, false, false);
    e.setFrame({x, y, w, h});
    setPath(e, {corner((a.x() - x) / w, (a.y() - y) / h), corner((b.x() - x) / w, (b.y() - y) / h)}, false);
}
void reshape(ProElement &e, const QList<ProPathPoint> &points, bool closed)
{
    const QRectF old = rectOf(e), box = SlideRenderer::path(points, closed, old).boundingRect();
    if (points.isEmpty()) return;
    const QTransform t = placed(e);
    const double w = qMax(1.0, box.width()), h = qMax(1.0, box.height());
    const QPointF c = t.map(box.center());
    e.setFrame({c.x() - w / 2, c.y() - h / 2, w, h});
    const double x0 = box.center().x() - w / 2, y0 = box.center().y() - h / 2;
    QList<ProPathPoint> out;
    for (const auto &p : points) out.append(mapped(p, [&](double x, double y) { return QPointF((old.x() + x * old.width() - x0) / w, (old.y() + y * old.height() - y0) / h); }));
    setPath(e, out, closed);
}
bool covers(const ProElement &e, const QPointF &p, double tolerance)
{
    const QRectF r = rectOf(e);
    const QPointF q = placed(e).inverted().map(p);
    if (isTextBox(e) || e.fillMedia()) return r.adjusted(-tolerance / 2, -tolerance / 2, tolerance / 2, tolerance / 2).contains(q);
    QPainterPath path = SlideRenderer::path(e, r);
    path.setFillRule(Qt::WindingFill);
    if (isPathClosed(e) && path.contains(q)) return true;
    QPainterPathStroker s;
    s.setWidth(qMax(e.strokeEnabled() ? e.strokeWidth() : 0, tolerance * 2));
    s.setCapStyle(Qt::FlatCap);
    s.setJoinStyle(Qt::MiterJoin);
    s.setMiterLimit(4);
    return s.createStroke(path).contains(q);
}

} // namespace amvon::editor
