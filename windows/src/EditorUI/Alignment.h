#pragma once
#include "CanvasOptions.h"
#include "Render/Snapping.h"
#include "Surface.h"

namespace amvon::editor {

/// What objects line up with on the canvas, and the lines that those being moved are on now.
class Alignment {
public:
    Alignment(const SlideSurface *view, const CanvasOptions *options) : view(view), options(options) {}
    /// The slide, its other objects, guides and the grid, apart from the objects that move.
    Snapping targets(const QSet<QString> &without) const;
    /// Lines, in points of the slide.
    QList<double> x, y;
    void clear() { x.clear(); y.clear(); }
    /// The lines these objects are on as they stand.
    void meet(const QList<ProElement> &list);
private:
    const SlideSurface *view;
    const CanvasOptions *options;
};

} // namespace amvon::editor
