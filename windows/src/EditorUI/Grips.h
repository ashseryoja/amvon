#pragma once
#include "Geometry.h"
#include "Surface.h"

namespace amvon::editor {

/// What can be taken hold of on the canvas: objects, the handles around those that are chosen, and the knob that turns one. Places are in points of the view.
class Grips {
public:
    explicit Grips(const SlideSurface *view) : view(view) {}
    /// Every object at this place, front first.
    QList<ProElement> under(const QPointF &v) const;
    /// The object a click means, front first; one that is selected already goes before.
    std::optional<ProElement> hit(const QPointF &v) const;
    /// Chosen objects that can be moved.
    QList<ProElement> movable() const;

    QList<std::pair<Handle, QPointF>> handles() const;
    std::optional<QPointF> knob() const;
    /// The nearest one that the pointer touches.
    std::optional<Handle> handleAt(const QPointF &v) const;
    bool isOnKnob(const QPointF &v) const { const auto k = knob(); return k && distance(*k, v) < 9; }
    /// The pointer over a handle: its arrows follow the way the object is turned.
    Qt::CursorShape cursor(const Handle &h) const;
private:
    bool showsHandles() const;
    const SlideSurface *view;
};

} // namespace amvon::editor
