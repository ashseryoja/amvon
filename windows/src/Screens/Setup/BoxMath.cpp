#include "BoxMath.h"
#include <cmath>
#include <utility>

namespace amvon::setup {

static std::pair<double, std::optional<double>> held(double place, double length, double all, double snap)
{
    // The middle goes first: a box as wide as the canvas is centred.
    for (const auto &[own, line] : {std::pair(length / 2, all / 2), std::pair(0.0, 0.0), std::pair(length, all)})
        if (std::abs(place + own - line) <= snap) return {line - own, line};
    return {std::round(place), std::nullopt};
}
BoxMath::Moved BoxMath::move(const QRectF &f, const QPointF &by, const QSizeF &canvas, double snap)
{
    const auto x = held(f.x() + by.x(), f.width(), canvas.width(), snap), y = held(f.y() + by.y(), f.height(), canvas.height(), snap);
    return {QRectF(x.first, y.first, f.width(), f.height()), x.second, y.second};
}
QVariantMap BoxMath::moved(const QRectF &frame, const QPointF &by, const QSizeF &canvas, double snap)
{
    const auto m = move(frame, by, canvas, snap);
    QVariantMap r{{QStringLiteral("frame"), m.frame}};
    if (m.x) r.insert(QStringLiteral("x"), *m.x);
    if (m.y) r.insert(QStringLiteral("y"), *m.y);
    return r;
}
QRectF BoxMath::resize(const QRectF &f, int n, const QPointF &by, const QSizeF &canvas, double snap, bool keepsShape)
{
    constexpr double least = 10;
    double x0 = f.x(), y0 = f.y(), x1 = f.x() + f.width(), y1 = f.y() + f.height();
    const auto stick = [snap](double v, double all) { for (const double line : {0.0, all / 2, all}) if (std::abs(v - line) <= snap) return line; return std::round(v); };
    const bool left = n == 0 || n == 6 || n == 7, right = n >= 2 && n <= 4, top = n >= 0 && n <= 2, bottom = n >= 4 && n <= 6;
    if (left) x0 = qMin(stick(x0 + by.x(), canvas.width()), x1 - least);
    if (right) x1 = qMax(stick(x1 + by.x(), canvas.width()), x0 + least);
    if (top) y0 = qMin(stick(y0 + by.y(), canvas.height()), y1 - least);
    if (bottom) y1 = qMax(stick(y1 + by.y(), canvas.height()), y0 + least);
    if (keepsShape && f.width() > 0 && f.height() > 0 && n % 2 == 0) {
        const double k = qMax((x1 - x0) / f.width(), (y1 - y0) / f.height()), w = f.width() * k, h = f.height() * k;
        if (left) x0 = x1 - w; else x1 = x0 + w;
        if (top) y0 = y1 - h; else y1 = y0 + h;
    }
    return QRectF(x0, y0, x1 - x0, y1 - y0);
}

} // namespace amvon::setup
