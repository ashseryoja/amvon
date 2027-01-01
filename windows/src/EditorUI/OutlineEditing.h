#pragma once
#include "Grips.h"

namespace amvon::editor {

/// Outlines on the canvas: the one being drawn with the pen, and the points of the one being edited. Places are in points of the view.
class OutlineEditing {
public:
    OutlineEditing(const SlideSurface *view, const Grips *grips) : view(view), grips(grips) {}
    /// Lets go of what belongs to a tool that is no longer in hand.
    void follow();

    // The pen
    const QList<ProPathPoint> &draft() const { return drawn; }
    /// A click: one more point, or the end of the outline. True while it goes on.
    bool add(const QPointF &v, int clicks);
    /// Pulling away from the point just added bends the line there.
    void bend(const QPointF &v);
    /// What was drawn becomes an object.
    void finish(bool closed);
    void takeBackPoint() { drawn.removeLast(); }
    void giveUp() { drawn.clear(); }

    // Points
    /// A point of the outline, or one of the two handles that bend the line at it.
    struct Held { int index = 0; enum Part { Point, In, Out } part = Point; };
    struct Press { bool isOutline = false; std::optional<Held> held; };
    /// A click while points are being edited: takes hold of one, curves or straightens it, or adds one. Anything else is left to the canvas.
    Press press(const QPointF &v, int clicks);
    /// To a place on the slide, from how the slide was. `alone`: the other handle of the point stays.
    void pull(const Held &held, const QPointF &to, const ProSlide &was, const QString &id, bool alone);
    /// After pulling: the box fits the outline again.
    void settle(const QString &id);
    std::optional<int> pointInUse() const { return active; }
    /// False when there is no point to delete.
    bool remove();
private:
    SlideEditor *editor() const { return view->editor(); }
    struct Spot { int index; double t, away; };
    /// The place on the line that the pointer touches.
    std::optional<Spot> nearest(const ProElement &e, const QPointF &v) const;
    void toggleCurve(int i);

    const SlideSurface *view;
    const Grips *grips;
    QList<ProPathPoint> drawn;
    std::optional<int> active;
};

} // namespace amvon::editor
