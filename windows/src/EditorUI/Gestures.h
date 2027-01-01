#pragma once
#include "Alignment.h"
#include "OutlineEditing.h"
#include <variant>

namespace amvon::editor {

/// What the left mouse button does on the canvas, one gesture at a time, from the press to the release. Places are in points of the view.
class Gestures {
public:
    Gestures(const SlideSurface *view, const CanvasOptions *options, const Grips *grips, OutlineEditing *outlines, Alignment *lines) : view(view), options(options), grips(grips), outlines(outlines), lines(lines) {}
    void down(const QPointF &v, int clicks, Qt::KeyboardModifiers m);
    void moved(const QPointF &v, Qt::KeyboardModifiers m);
    void up(const QPointF &v);
    /// Takes back what is being done.
    void stop();

    bool isBusy() const { return !std::holds_alternative<std::monostate>(drag); }
    /// Something is being given its place, so the lines it meets help.
    bool isPlacing() const;
    /// The frame objects are being chosen with, on the slide.
    std::optional<QRectF> marquee() const { return frame; }
    /// What is being drawn by hand, on the slide.
    QList<QPointF> sketch() const { const auto *d = std::get_if<Freehand>(&drag); return d ? d->points : QList<QPointF>(); }
    /// The numbers of what is being done, for beside the pointer.
    QString readout() const { return reading; }
private:
    struct Press { QPointF at; QString only; };
    struct Marquee { QPointF at; QSet<QString> keep; };
    struct Move { QPointF at; ProSlide was; QRectF box; };
    struct Resize { Handle handle; QPointF grab; ProSlide was; QRectF box; double turn = 0; };
    struct Rotate { ProSlide was; QPointF center; double start = 0; };
    struct End { int index = 0; ProSlide was; };
    struct Guide { QString id; };
    struct Pen {};
    struct Freehand { QList<QPointF> points; };
    struct Point { OutlineEditing::Held held; ProSlide was; QString id; };
    using Drag = std::variant<std::monostate, Press, Marquee, Move, Resize, Rotate, End, Guide, Pen, Freehand, Point>;

    // What a press takes hold of. False when it is nothing of that kind.
    void pressRuler(const QPointF &v);
    bool pressTool(const QPointF &v, int clicks);
    bool pressHandle(const QPointF &v);
    void pressObject(const QPointF &v, int clicks, Qt::KeyboardModifiers m);
    /// The guide lying here.
    std::optional<QString> guideAt(const QPointF &v, double within, std::optional<bool> vertical = std::nullopt) const;

    /// Where the pointer is during a gesture: in the view and on the slide. `isFree`: nothing holds it; `within`: how near something has to be to hold it.
    struct Pointer { QPointF v, p; Qt::KeyboardModifiers keys; bool isFree; double within; };
    void drags(const std::monostate &, const Pointer &) {}
    void drags(const Press &d, const Pointer &to);
    void drags(const Marquee &d, const Pointer &to);
    void drags(const Move &d, const Pointer &to);
    void drags(const Resize &d, const Pointer &to);
    void drags(const Rotate &d, const Pointer &to);
    void drags(const End &d, const Pointer &to);
    void drags(const Guide &d, const Pointer &to);
    void drags(const Pen &, const Pointer &to) { outlines->bend(to.v); }
    void drags(const Freehand &d, const Pointer &to) { drag = Freehand{d.points + QList{to.p}}; }
    void drags(const Point &d, const Pointer &to);

    void drops(const Press &d);
    void drops(const Resize &d);
    void drops(const Guide &d, const QPointF &v);
    void drops(const Freehand &d);
    void clear() { frame.reset(); lines->clear(); reading.clear(); }

    SlideEditor *editor() const { return view->editor(); }
    const SlideSurface *view;
    const CanvasOptions *options;
    const Grips *grips;
    OutlineEditing *outlines;
    Alignment *lines;
    Drag drag;
    std::optional<QRectF> frame;
    QString reading;
};

} // namespace amvon::editor
