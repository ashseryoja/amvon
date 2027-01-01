#pragma once
#include "Alignment.h"
#include "Grips.h"

class QPainter;

namespace amvon::editor {

/// Draws what lies over the slide on the canvas: helpers such as grid and rulers, frames and handles, lines.
class CanvasPainter {
public:
    CanvasPainter(QPainter *p, const SlideSurface &view, const CanvasOptions &options) : p(p), view(view), options(options) {}

    // Helpers
    void edge();
    void grid();
    void safeArea();
    void guideLines(const QList<ProGuide> &list);
    /// With a knob on them for every guide.
    void rulers(const QList<ProGuide> &list);

    // Objects
    /// Names live sources and words that do not fit, and frames what is chosen or typed in, with its handles.
    void objects(const SlideEditor &e, const Grips &grips);
    /// The centre of the slide, quietly, and every line that what is dragged is on.
    void alignment(const Alignment &lines);
    /// The frame objects are being chosen with, on the slide.
    void marquee(const QRectF &r);

    // Outlines
    /// What the pen has drawn, and the way to where the next point would come.
    void pen(const QList<ProPathPoint> &draft, std::optional<QPointF> next);
    /// What is being drawn by hand, on the slide.
    void sketch(const QList<QPointF> &points);
    /// The outline being edited with its points; the one in use shows its handles.
    void points(const ProElement &e, std::optional<int> inUse);

    /// A few words beside the pointer.
    void chip(const QString &words, const QPointF &at);
private:
    void knob(const QPointF &at, bool round = false, bool filled = true, double size = 8);
    QPainter *p;
    const SlideSurface &view;
    const CanvasOptions &options;
};

} // namespace amvon::editor
