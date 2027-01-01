#include "Grips.h"
#include <cmath>

namespace amvon::editor {

// MARK: Objects
QList<ProElement> Grips::under(const QPointF &v) const
{
    QList<ProElement> out;
    const auto *e = view->editor();
    const QPointF p = view->toSlide(v);
    if (e) for (auto i = e->elements().size() - 1; i >= 0; --i) if (const auto &x = e->elements()[i]; !x.isHidden() && covers(x, p, 5 / view->scale())) out.append(x);
    return out;
}
std::optional<ProElement> Grips::hit(const QPointF &v) const
{
    auto l = under(v);
    l.removeIf([](const ProElement &x) { return x.isLocked(); });
    for (const auto &x : l) if (view->editor()->selection().contains(x.id())) return x;
    return l.isEmpty() ? std::nullopt : std::optional(l.first());
}
QList<ProElement> Grips::movable() const
{
    const auto *e = view->editor();
    auto l = e ? e->selected() : QList<ProElement>();
    l.removeIf([](const ProElement &x) { return x.isLocked() || x.isHidden(); });
    return l;
}

// MARK: Handles
bool Grips::showsHandles() const { const auto *e = view->editor(); return e && !e->typing() && e->tool() == SlideEditor::Tool::Select; }
QList<std::pair<Handle, QPointF>> Grips::handles() const
{
    QList<std::pair<Handle, QPointF>> out;
    if (!showsHandles()) return out;
    const auto list = movable();
    if (list.isEmpty()) return out;
    if (list.size() == 1) {
        const auto &one = list.first();
        if (isLine(one)) { const auto pts = one.path(); for (int i = 0; i < 2; ++i) out.append({Handle{i ? 2 : -2, 0}, view->toView(onSlide(one, pts[i].x, pts[i].y))}); return out; }
        const bool isSmall = qMin(one.frame().width, one.frame().height) * view->scale() < 24;
        const auto t = placed(one);
        for (const auto &h : Handle::all()) if (!isSmall || (h.dx && h.dy)) out.append({h, view->toView(t.map(h.in(rectOf(one))))});
        return out;
    }
    const QRectF box = boundsOf(list);
    for (const auto &h : Handle::all()) if (h.dx && h.dy) out.append({h, view->toView(h.in(box))});
    return out;
}
std::optional<QPointF> Grips::knob() const
{
    if (!showsHandles()) return std::nullopt;
    const auto list = movable();
    if (list.size() != 1 || isLine(list.first())) return std::nullopt;
    const QRectF r = rectOf(list.first());
    return view->toView(r.center() + turned({0, -(r.height() / 2 + 22 / view->scale())}, list.first().rotation()));
}
std::optional<Handle> Grips::handleAt(const QPointF &v) const
{
    std::optional<Handle> best;
    double least = 9;
    for (const auto &[h, at] : handles()) if (const double away = distance(at, v); away < least) { best = h; least = away; }
    return best;
}
Qt::CursorShape Grips::cursor(const Handle &h) const
{
    if (qAbs(h.dx) == 2) return Qt::CrossCursor;
    const auto l = movable();
    const double angle = qRadiansToDegrees(std::atan2(double(h.dy), double(h.dx))) + (l.size() == 1 ? l.first().rotation() : 0);
    switch (int(std::round(std::fmod(angle + 720, 180) / 45)) % 4) { case 0: return Qt::SizeHorCursor; case 1: return Qt::SizeFDiagCursor; case 2: return Qt::SizeVerCursor; default: return Qt::SizeBDiagCursor; }
}

} // namespace amvon::editor
