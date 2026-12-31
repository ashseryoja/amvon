#pragma once
#include <QList>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QVariantMap>
#include <optional>
#include <qqmlregistration.h>

namespace amvon {

/// Lines a box holds on to while it is moved over a slide: the slide's edges and centre, other boxes, guides. The same everywhere boxes are dragged.
struct Snapping {
    /// Lines to hold on to, across and down, in points of the slide.
    QList<double> x, y;
    std::optional<double> grid;
    Snapping() = default;
    /// `others`: boxes whose edges and centres count too.
    explicit Snapping(const QSizeF &size, const QList<QRectF> &others = {});
    void add(const QRectF &box);

    struct Hold { double shift = 0; QList<double> lines; };
    /// The shift that puts the nearest of `edges` on a line, and all the lines the box touches then: a box as wide as the slide touches both edges and the centre.
    static Hold hold(const QList<double> &edges, const QList<double> &lines, const std::optional<double> &grid, double within);
    /// The lines that run exactly through one of `edges`.
    static QList<double> touched(const QList<double> &edges, const QList<double> &lines);
    static QList<double> across(const QRectF &r) { return {r.left(), r.center().x(), r.right()}; }
    static QList<double> down(const QRectF &r) { return {r.top(), r.center().y(), r.bottom()}; }
};

/// Where a drag leaves a box: for `BoxCanvas.qml`.
class BoxMath : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    using QObject::QObject;
    struct Placed { QRectF frame; QList<double> x, y; };
    /// Moves a box; its edges and centre hold on to lines nearer than `snap`. Elsewhere it stays on whole points.
    static Placed move(const QRectF &frame, const QPointF &by, const Snapping &along, double snap);
    /// Pulls one of eight handles, which run clockwise from the top left corner. The other side stays where it is, also when the box is turned.
    static Placed resize(const QRectF &frame, int handle, const QPointF &by, const Snapping &along, double snap, bool keepsShape = false, double turn = 0);
    /// `box` as the drag found it: {id, x, y, width, height, rotation}; `boxes`: all of them. Answers {frame, x: [lines], y: [lines]}.
    Q_INVOKABLE static QVariantMap moved(const QVariantMap &box, const QPointF &by, const QSizeF &canvas, const QVariantList &boxes, double snap);
    Q_INVOKABLE static QVariantMap resized(const QVariantMap &box, int handle, const QPointF &by, const QSizeF &canvas, const QVariantList &boxes, double snap, bool keepsShape);
};

} // namespace amvon
