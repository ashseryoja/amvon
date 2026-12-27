#pragma once
#include "Render/SlideRenderer.h"

// Boxes, handles, snapping and outlines of the canvas. The same as Sources/EditorUI/Geometry.swift.

namespace amvon::editor {

/// Which side or corner of a box is being pulled: −1, 0 or 1 in each direction. The ends of a line are −2 and 2.
struct Handle {
    int dx = 0, dy = 0;
    static const QList<Handle> &all();
    QPointF in(const QRectF &r) const { return {r.center().x() + dx * r.width() / 2, r.center().y() + dy * r.height() / 2}; }
    bool operator==(const Handle &) const = default;
};
QPointF turned(const QPointF &p, double degrees);
double distance(const QPointF &a, const QPointF &b);
double rounded(double v);
/// "12" or "12.5".
QString number(double v);

namespace geometry {
/// The box after pulling a handle to `p`. The opposite side stays where it is, also when the box is turned.
QRectF resize(const QRectF &f, double rotation, const Handle &h, const QPointF &p, bool keepsRatio, bool fromCenter);
/// Places `f` in the new group box the way it stood in the old one.
QRectF rescale(const QRectF &f, const QRectF &from, const QRectF &to);

struct Targets { QList<double> x, y; std::optional<double> grid; };
struct Snap { double shift = 0; std::optional<double> line; };
/// Shift that puts one of `edges` on the nearest target, and that target.
Snap snap(const QList<double> &edges, const QList<double> &targets, const std::optional<double> &grid, double within);
/// Fewer points for a hand-drawn line, then a smooth curve through them.
QList<ProPathPoint> smooth(const QList<QPointF> &raw, double tolerance, bool closed);
}

ProPathPoint corner(double x, double y);
template<class F> ProPathPoint mapped(const ProPathPoint &p, F f)
{
    const QPointF a = f(p.x, p.y), b = f(p.inX, p.inY), c = f(p.outX, p.outY);
    return {a.x(), a.y(), b.x(), b.y(), c.x(), c.y()};
}

QRectF rectOf(const ProElement &e);
/// Rotation and mirroring of an object on the slide.
QTransform placed(const ProElement &e);
/// The upright box around the object as it stands, rotation included.
QRectF boundsOf(const ProElement &e);
QRectF boundsOf(const QList<ProElement> &list);
/// Point of the outline (unit space) on the slide, and back.
QPointF onSlide(const ProElement &e, double x, double y);
QPointF inOutline(const ProElement &e, const QPointF &p);
/// An open path with two points: a plain line, handled by its ends.
bool isLine(const ProElement &e);
void setLine(ProElement &e, const QPointF &a, const QPointF &b);
/// Replaces the outline and fits the box around it, keeping every point where it is on the slide.
void reshape(ProElement &e, const QList<ProPathPoint> &points, bool closed);
/// Whether a click at `p` (slide coordinates) means this object.
bool covers(const ProElement &e, const QPointF &p, double tolerance);

} // namespace amvon::editor
