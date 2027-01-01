#include "OutlineEditing.h"
#include <utility>

namespace amvon::editor {

void OutlineEditing::follow()
{
    if (editor()->tool() != SlideEditor::Tool::Pen) drawn.clear();
    if (editor()->tool() != SlideEditor::Tool::Points) active.reset();
}

// MARK: The pen
bool OutlineEditing::add(const QPointF &v, int clicks)
{
    if (clicks > 1) { finish(false); return false; }
    if (drawn.size() > 1 && distance(view->toView({drawn.first().x, drawn.first().y}), v) < 9) { finish(true); return false; }
    const QPointF p = view->toSlide(v);
    drawn.append(corner(p.x(), p.y()));
    return true;
}
void OutlineEditing::bend(const QPointF &v)
{
    if (drawn.isEmpty()) return;
    auto &d = drawn.last();
    if (distance(view->toView({d.x, d.y}), v) <= 4) return;
    const QPointF p = view->toSlide(v);
    d.outX = p.x(); d.outY = p.y(); d.inX = 2 * d.x - p.x(); d.inY = 2 * d.y - p.y();
}
void OutlineEditing::finish(bool closed)
{
    const auto pts = std::exchange(drawn, {});
    editor()->insertPath(pts, closed);
    editor()->commit();
    editor()->setTool(SlideEditor::Tool::Select);
}

// MARK: Points
struct Cut { ProPathPoint a, middle, b; };
static Cut bezier(ProPathPoint a, ProPathPoint b, double t)
{
    const auto mix = [t](const QPointF &p, const QPointF &q) { return p + (q - p) * t; };
    const QPointF p0(a.x, a.y), p1(a.outX, a.outY), p2(b.inX, b.inY), p3(b.x, b.y);
    if (p0 == p1 && p2 == p3) { const QPointF m = mix(p0, p3); return {a, corner(m.x(), m.y()), b}; }
    const QPointF q0 = mix(p0, p1), q1 = mix(p1, p2), q2 = mix(p2, p3), r0 = mix(q0, q1), r1 = mix(q1, q2), s = mix(r0, r1);
    a.outX = q0.x(); a.outY = q0.y(); b.inX = q2.x(); b.inY = q2.y();
    return {a, {s.x(), s.y(), r0.x(), r0.y(), r1.x(), r1.y()}, b};
}
std::optional<OutlineEditing::Spot> OutlineEditing::nearest(const ProElement &x, const QPointF &v) const
{
    const auto pts = x.path();
    std::optional<Spot> best;
    const auto count = isPathClosed(x) ? pts.size() : pts.size() - 1;
    for (qsizetype i = 0; i < count; ++i) for (int n = 1; n < 24; ++n) {
        const double t = n / 24.0;
        const auto m = bezier(pts[i], pts[(i + 1) % pts.size()], t).middle;
        const double away = distance(view->toView(onSlide(x, m.x, m.y)), v);
        if (away < (best ? best->away : 10)) best = Spot{int(i), t, away};
    }
    return best;
}
OutlineEditing::Press OutlineEditing::press(const QPointF &v, int clicks)
{
    auto *e = editor();
    const QString id = e->pointsOf();
    const auto *found = e->element(id);
    if (!found) return {};
    const ProElement x = *found;
    auto pts = x.path();
    const auto away = [&](double a, double b) { return distance(view->toView(onSlide(x, a, b)), v); };
    if (active && *active < pts.size()) {
        const auto &q = pts[*active];
        if ((q.inX != q.x || q.inY != q.y) && away(q.inX, q.inY) < 8) return {true, Held{*active, Held::In}};
        if ((q.outX != q.x || q.outY != q.y) && away(q.outX, q.outY) < 8) return {true, Held{*active, Held::Out}};
    }
    int best = -1;
    double least = 9;
    for (int i = 0; i < pts.size(); ++i) if (const double d = away(pts[i].x, pts[i].y); d < least) { best = i; least = d; }
    if (best >= 0) {
        active = best;
        if (clicks != 2) return {true, Held{best, Held::Point}};
        toggleCurve(best);
        return {true, {}};
    }
    const auto spot = nearest(x, v);
    if (clicks == 2 && spot) {
        const auto j = (spot->index + 1) % pts.size();
        const auto c = bezier(pts[spot->index], pts[j], spot->t);
        pts[spot->index] = c.a; pts[j] = c.b; pts.insert(spot->index + 1, c.middle);
        active = spot->index + 1;
        e->apply(QStringLiteral("Add point"), [&](ProSlide &s) { editElement(s, id, [&](ProElement &one) { setPath(one, pts, isPathClosed(x)); }); });
        e->commit();
        return {true, {}};
    }
    if (spot) return {true, {}};
    if (const auto other = grips->hit(v); !other || other->id() != id) { e->setTool(SlideEditor::Tool::Select); return {}; }
    return {true, {}};
}
void OutlineEditing::pull(const Held &held, const QPointF &to, const ProSlide &was, const QString &id, bool alone)
{
    const auto x = element(was, id);
    if (!x) return;
    auto pts = x->path();
    if (held.index >= pts.size()) return;
    const QPointF u = inOutline(*x, to);
    auto &q = pts[held.index];
    switch (held.part) {
    case Held::Point: { const double dx = u.x() - q.x, dy = u.y() - q.y; q = mapped(q, [=](double a, double b) { return QPointF(a + dx, b + dy); }); break; }
    case Held::In: q.inX = u.x(); q.inY = u.y(); if (!alone) { q.outX = 2 * q.x - u.x(); q.outY = 2 * q.y - u.y(); } break;
    case Held::Out: q.outX = u.x(); q.outY = u.y(); if (!alone) { q.inX = 2 * q.x - u.x(); q.inY = 2 * q.y - u.y(); } break;
    }
    ProSlide s = was;
    editElement(s, id, [&](ProElement &one) { setPath(one, pts, isPathClosed(*x)); });
    editor()->preview(QStringLiteral("Move point"), s);
}
void OutlineEditing::settle(const QString &id)
{
    auto *e = editor();
    if (const auto *x = e->element(id)) {
        ProSlide s = e->slide();
        const auto pts = x->path();
        const bool closed = isPathClosed(*x);
        editElement(s, id, [&](ProElement &one) { reshape(one, pts, closed); });
        e->preview(QStringLiteral("Move point"), s);
    }
    e->commit();
}
void OutlineEditing::toggleCurve(int i)
{
    auto *e = editor();
    const auto *x = e->element(e->pointsOf());
    if (!x || i >= x->path().size()) return;
    auto pts = x->path();
    const auto n = pts.size();
    const auto p = pts[i];
    const bool curved = p.isCurved(), closed = isPathClosed(*x);
    if (curved) pts[i] = corner(p.x, p.y);
    else { const auto &a = pts[(i - 1 + n) % n], &b = pts[(i + 1) % n]; const double dx = (b.x - a.x) / 6, dy = (b.y - a.y) / 6; pts[i] = {p.x, p.y, p.x - dx, p.y - dy, p.x + dx, p.y + dy}; }
    e->apply(curved ? QStringLiteral("Straighten point") : QStringLiteral("Curve point"), [&](ProSlide &s) { editElement(s, e->pointsOf(), [&](ProElement &one) { reshape(one, pts, closed); }); });
    e->commit();
}
bool OutlineEditing::remove()
{
    auto *e = editor();
    const auto *x = e->tool() == SlideEditor::Tool::Points ? e->element(e->pointsOf()) : nullptr;
    if (!x || !active || x->path().size() <= 2 || *active >= x->path().size()) return false;
    auto pts = x->path();
    pts.removeAt(*active);
    active.reset();
    const bool closed = isPathClosed(*x);
    e->apply(QStringLiteral("Delete point"), [&](ProSlide &s) { editElement(s, e->pointsOf(), [&](ProElement &one) { reshape(one, pts, closed); }); });
    e->commit();
    return true;
}

} // namespace amvon::editor
