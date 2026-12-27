#pragma once
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QVariantMap>
#include <optional>
#include <qqmlregistration.h>

namespace amvon::setup {

/// Where boxes on a canvas go when they are dragged. All numbers are pixels of the canvas; `snap` is how near a line pulls, 0 for not at all.
class BoxMath : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    using QObject::QObject;
    struct Moved { QRectF frame; std::optional<double> x, y; };
    /// Moves a box; its edges and middle hold on to the edges and middle of the canvas. `x`, `y`: the lines it holds on to.
    static Moved move(const QRectF &frame, const QPointF &by, const QSizeF &canvas, double snap);
    /// Handles run clockwise from the top left corner.
    static QRectF resize(const QRectF &frame, int handle, const QPointF &by, const QSizeF &canvas, double snap, bool keepsShape = false);
    /// {frame, x, y}; a line that is not touched is missing.
    Q_INVOKABLE static QVariantMap moved(const QRectF &frame, const QPointF &by, const QSizeF &canvas, double snap);
    Q_INVOKABLE static QRectF resized(const QRectF &frame, int handle, const QPointF &by, const QSizeF &canvas, double snap, bool keepsShape) { return resize(frame, handle, by, canvas, snap, keepsShape); }
};

} // namespace amvon::setup
