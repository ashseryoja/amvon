#include "Geometry.h"
#include <QPolygonF>
#include <cmath>

namespace amvon::geometry {

QTransform cornerPin(const QList<ProSize> &o, const QSizeF &s)
{
    if (o.size() != 4 || s.isEmpty()) return {};
    bool moves = false;
    for (const auto &c : o) moves = moves || c.width != 0 || c.height != 0;
    if (!moves) return {};
    const QPolygonF from{QPointF(0, 0), QPointF(s.width(), 0), QPointF(s.width(), s.height()), QPointF(0, s.height())};
    QPolygonF to;
    for (int i = 0; i < 4; ++i) to.append(from[i] + QPointF(o[i].width * s.width(), o[i].height * s.height()));
    QTransform t;
    return QTransform::quadToQuad(from, to, t) && std::abs(t.determinant()) > 1e-9 ? t : QTransform();
}
QRectF fit(double aspect, const QSizeF &s)
{
    if (s.isEmpty() || !(aspect > 0)) return {};
    const double w = qMin(s.width(), s.height() * aspect), h = qMin(s.height(), s.width() / aspect);
    const QRectF r((s.width() - w) / 2, (s.height() - h) / 2, w, h);
    return r.x() < 1.01 && r.y() < 1.01 ? QRectF({0, 0}, s) : r;
}
QRect pixels(const OutputTarget &t, const QRect &d)
{
    const auto &f = t.frame;
    const double w = qBound(0.02, f.width, 1.0), h = qBound(0.02, f.height, 1.0), x = qBound(0.0, f.x, 1 - w), y = qBound(0.0, f.y, 1 - h);
    // Edges are rounded, not sizes: neighbours meet without a gap and without an overlap.
    const int left = qRound(x * d.width()), top = qRound(y * d.height()), right = qRound((x + w) * d.width()), bottom = qRound((y + h) * d.height());
    return QRect(d.x() + left, d.y() + top, qMax(1, right - left), qMax(1, bottom - top));
}
QRect shaped(const QRect &r, const QMargins &m, double aspect, bool widthLeads, bool keepsRight, bool keepsBottom, const QSize &least)
{
    double w = r.width() - m.left() - m.right(), h = r.height() - m.top() - m.bottom();
    if (widthLeads) h = w / aspect; else w = h * aspect;
    if (const double k = qMax(least.width() / qMax(w, 1.0), least.height() / qMax(h, 1.0)); k > 1) { w *= k; h *= k; }
    const QSize s(qRound(w) + m.left() + m.right(), qRound(h) + m.top() + m.bottom());
    return QRect(keepsRight ? r.x() + r.width() - s.width() : r.x(), keepsBottom ? r.y() + r.height() - s.height() : r.y(), s.width(), s.height());
}

Correction::Correction(const OutputTarget &t, const OutputPlan::Blend &b) : left(qBound(0.0, b.left, 1.0)), right(qBound(0.0, b.right, 1.0))
{
    if (t.alphaKey) { isKey = true; return; }
    if (t.gamma != 0) power = std::pow(2, -t.gamma);
    lift = t.black * 0.05; // full strength lifts black to a quarter of the scale as people see it
    gain = {(1 + t.red) * (1 - lift), (1 + t.green) * (1 - lift), (1 + t.blue) * (1 - lift)};
}

} // namespace amvon::geometry
