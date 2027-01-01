#include "Alignment.h"
#include "Geometry.h"

namespace amvon::editor {

Snapping Alignment::targets(const QSet<QString> &without) const
{
    const auto *e = view->editor();
    Snapping t(view->slideSize());
    for (const auto &x : e->elements()) if (!without.contains(x.id()) && !x.isHidden()) t.add(boundsOf(x));
    if (options->showsGuides()) for (const auto &g : guides(e->slide())) (g.isVertical ? t.x : t.y).append(g.position);
    if (options->showsGrid()) t.grid = options->gridStep();
    return t;
}
void Alignment::meet(const QList<ProElement> &list)
{
    QSet<QString> ids;
    for (const auto &one : list) ids.insert(one.id());
    const QRectF b = boundsOf(list);
    const auto t = targets(ids);
    x = Snapping::touched(Snapping::across(b), t.x);
    y = Snapping::touched(Snapping::down(b), t.y);
}

} // namespace amvon::editor
