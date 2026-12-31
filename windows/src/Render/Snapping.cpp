#include "Snapping.h"
#include <QTransform>
#include <algorithm>
#include <cmath>

namespace amvon {

Snapping::Snapping(const QSizeF &s, const QList<QRectF> &others) : x{0, s.width() / 2, s.width()}, y{0, s.height() / 2, s.height()}
{
    for (const auto &r : others) add(r);
}
void Snapping::add(const QRectF &r) { x += across(r); y += down(r); }
QList<double> Snapping::touched(const QList<double> &edges, const QList<double> &lines)
{
    QList<double> out;
    for (const double l : lines) if (!out.contains(l) && std::any_of(edges.cbegin(), edges.cend(), [l](double e) { return std::abs(e - l) < 0.01; })) out.append(l);
    std::sort(out.begin(), out.end());
    return out;
}
Snapping::Hold Snapping::hold(const QList<double> &edges, const QList<double> &lines, const std::optional<double> &grid, double within)
{
    std::optional<double> best;
    for (const double e : edges) for (const double l : lines) if (std::abs(l - e) <= within && (!best || std::abs(l - e) < std::abs(*best))) best = l - e;
    if (best) {
        auto moved = edges;
        for (auto &e : moved) e += *best;
        return {*best, touched(moved, lines)};
    }
    if (grid && *grid > 0 && !edges.isEmpty()) {
        const double e = edges.first(), l = std::round(e / *grid) * *grid;
        if (std::abs(l - e) <= std::max(within, *grid / 2)) return {l - e, {}};
    }
    return {};
}

BoxMath::Placed BoxMath::move(const QRectF &f, const QPointF &by, const Snapping &s, double snap)
{
    const auto one = [snap](double at, double length, const QList<double> &lines) -> std::pair<double, QList<double>> {
        const auto h = snap > 0 ? Snapping::hold({at, at + length / 2, at + length}, lines, {}, snap) : Snapping::Hold();
        return {h.lines.isEmpty() ? std::round(at) : at + h.shift, h.lines};
    };
    const auto x = one(f.x() + by.x(), f.width(), s.x), y = one(f.y() + by.y(), f.height(), s.y);
    return {QRectF(x.first, y.first, f.width(), f.height()), x.second, y.second};
}
BoxMath::Placed BoxMath::resize(const QRectF &f, int n, const QPointF &way, const Snapping &s, double snap, bool keepsShape, double turn)
{
    constexpr double least = 10;
    // Along the box's own sides.
    const QPointF by = QTransform().rotate(-turn).map(way);
    const bool pulls = snap > 0 && turn == 0;
    double x0 = f.left(), y0 = f.top(), x1 = f.right(), y1 = f.bottom();
    const auto stick = [&](double v, const QList<double> &lines) { const auto h = pulls ? Snapping::hold({v}, lines, {}, snap) : Snapping::Hold(); return h.lines.isEmpty() ? std::round(v) : v + h.shift; };
    const bool left = n == 0 || n == 6 || n == 7, right = n >= 2 && n <= 4, top = n >= 0 && n <= 2, bottom = n >= 4 && n <= 6;
    if (left) x0 = std::min(stick(x0 + by.x(), s.x), x1 - least);
    if (right) x1 = std::max(stick(x1 + by.x(), s.x), x0 + least);
    if (top) y0 = std::min(stick(y0 + by.y(), s.y), y1 - least);
    if (bottom) y1 = std::max(stick(y1 + by.y(), s.y), y0 + least);
    if (keepsShape && f.width() > 0 && f.height() > 0 && n % 2 == 0) {
        const double k = std::max((x1 - x0) / f.width(), (y1 - y0) / f.height()), w = f.width() * k, h = f.height() * k;
        if (left) x0 = x1 - w; else x1 = x0 + w;
        if (top) y0 = y1 - h; else y1 = y0 + h;
    }
    const double w = x1 - x0, h = y1 - y0;
    if (turn != 0) { // the centre moves along the turned sides
        const QPointF c = f.center() + QTransform().rotate(turn).map(QPointF((x0 + x1) / 2, (y0 + y1) / 2) - f.center());
        return {QRectF(c.x() - w / 2, c.y() - h / 2, w, h), {}, {}};
    }
    Placed r{QRectF(x0, y0, w, h), {}, {}};
    if (pulls && (left || right)) r.x = Snapping::touched({left ? x0 : x1}, s.x);
    if (pulls && (top || bottom)) r.y = Snapping::touched({top ? y0 : y1}, s.y);
    return r;
}

static QRectF frameOf(const QVariantMap &b)
{
    const auto n = [&](const char *k) { return b.value(QLatin1String(k)).toDouble(); };
    return {n("x"), n("y"), n("width"), n("height")};
}
static Snapping along(const QVariantMap &box, const QSizeF &canvas, const QVariantList &boxes)
{
    Snapping s(canvas);
    for (const auto &v : boxes) { const auto b = v.toMap(); if (b.value(QStringLiteral("id")) != box.value(QStringLiteral("id")) && b.value(QStringLiteral("rotation")).toDouble() == 0) s.add(frameOf(b)); }
    return s;
}
static QVariantMap answer(const BoxMath::Placed &p)
{
    const auto list = [](const QList<double> &l) { QVariantList out; for (const double v : l) out.append(v); return out; };
    return {{QStringLiteral("frame"), p.frame}, {QStringLiteral("x"), list(p.x)}, {QStringLiteral("y"), list(p.y)}};
}
QVariantMap BoxMath::moved(const QVariantMap &box, const QPointF &by, const QSizeF &canvas, const QVariantList &boxes, double snap) { return answer(move(frameOf(box), by, along(box, canvas, boxes), snap)); }
QVariantMap BoxMath::resized(const QVariantMap &box, int handle, const QPointF &by, const QSizeF &canvas, const QVariantList &boxes, double snap, bool keepsShape)
{
    return answer(resize(frameOf(box), handle, by, along(box, canvas, boxes), snap, keepsShape, box.value(QStringLiteral("rotation")).toDouble()));
}

} // namespace amvon
