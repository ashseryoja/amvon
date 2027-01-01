#include "Gestures.h"
#include "Core/Words.h"
#include <cmath>
#include <utility>

namespace amvon::editor {

// MARK: The press
void Gestures::down(const QPointF &v, int clicks, Qt::KeyboardModifiers m)
{
    drag = {};
    if (!editor() || !editor()->hasSlide()) return;
    if (options->isOnRuler(v)) pressRuler(v);
    else if (!pressTool(v, clicks) && !(clicks == 1 && pressHandle(v))) pressObject(v, clicks, m);
}
std::optional<QString> Gestures::guideAt(const QPointF &v, double within, std::optional<bool> vertical) const
{
    for (const auto &g : guides(editor()->slide())) if (g.isVertical == vertical.value_or(g.isVertical) && qAbs(g.isVertical ? v.x() - view->toView({g.position, 0}).x() : v.y() - view->toView({0, g.position}).y()) < within) return g.id;
    return std::nullopt;
}
void Gestures::pressRuler(const QPointF &v)
{
    const double w = options->ruler();
    if (!options->showsGuides() || (v.x() < w && v.y() < w)) return;
    // Take a guide by its knob, or pull out a new one: from the top ruler a horizontal one, from the left a vertical one.
    const bool top = v.y() < w;
    if (const auto id = guideAt(v, 6, top)) { drag = Guide{*id}; return; }
    auto *e = editor();
    e->endTyping();
    const QPointF p = view->toSlide(v);
    ProGuide g;
    g.isVertical = !top; g.position = top ? p.y() : p.x();
    ProSlide s = e->slide();
    setGuides(s, guides(s) + QList{g});
    drag = Guide{g.id};
    e->preview(QStringLiteral("Add guide"), s);
}
bool Gestures::pressTool(const QPointF &v, int clicks)
{
    auto *e = editor();
    switch (e->tool()) {
    case SlideEditor::Tool::Freehand: drag = Freehand{{view->toSlide(v)}}; return true;
    case SlideEditor::Tool::Pen: if (outlines->add(v, clicks)) drag = Pen{}; return true;
    case SlideEditor::Tool::Points: {
        const QString id = e->pointsOf();
        const auto hit = outlines->press(v, clicks);
        if (hit.held) drag = Point{*hit.held, e->slide(), id};
        return hit.isOutline;
    }
    case SlideEditor::Tool::Select: break;
    }
    return false;
}
bool Gestures::pressHandle(const QPointF &v)
{
    auto *e = editor();
    const auto list = grips->movable();
    const QPointF p = view->toSlide(v);
    if (grips->isOnKnob(v)) {
        const QPointF c = rectOf(list.first()).center();
        drag = Rotate{e->slide(), c, qRadiansToDegrees(std::atan2(p.y() - c.y(), p.x() - c.x())) - list.first().rotation()};
        return true;
    }
    const auto h = grips->handleAt(v);
    if (!h) return false;
    if (qAbs(h->dx) == 2) { drag = End{h->dx < 0 ? 0 : 1, e->slide()}; return true; }
    const bool one = list.size() == 1;
    const QRectF box = one ? rectOf(list.first()) : boundsOf(list);
    drag = Resize{*h, p - (one ? placed(list.first()).map(h->in(box)) : h->in(box)), e->slide(), box, one ? list.first().rotation() : 0};
    return true;
}
void Gestures::pressObject(const QPointF &v, int clicks, Qt::KeyboardModifiers m)
{
    if (clicks > 2) return;
    auto *e = editor();
    const QPointF p = view->toSlide(v);
    auto behind = grips->under(v);
    behind.removeIf([](const ProElement &x) { return x.isLocked(); });
    // What is seen on top is meant. With Ctrl it is what the first click reached behind it.
    if (clicks == 2 && !behind.isEmpty()) {
        const ProElement x = m & Qt::ControlModifier ? *grips->hit(v) : behind.first();
        if (shape(x).kind == ProShape::Kind::Custom && !isTextBox(x)) { e->select({x.id()}); e->setTool(SlideEditor::Tool::Points, x.id()); }
        else e->beginTyping(x.id());
        return;
    }
    // Ctrl-click reaches what lies behind; where nothing does, it adds and takes away like Shift.
    if (m & Qt::ControlModifier && behind.size() > 1) {
        qsizetype i = -1;
        for (qsizetype n = 0; n < behind.size() && i < 0; ++n) if (e->selection().contains(behind[n].id())) i = n;
        e->select({behind[(i + 1) % behind.size()].id()});
        drag = Press{p, {}};
        return;
    }
    const bool adds = m & (Qt::ShiftModifier | Qt::ControlModifier);
    if (const auto x = grips->hit(v)) {
        const bool on = e->selection().contains(x->id());
        if (adds) { auto s = e->selection(); if (on) s.remove(x->id()); else s.insert(x->id()); e->select(s); if (on) return; }
        else if (!on) e->select({x->id()});
        // A click that does not become a drag chooses what lies on top.
        drag = Press{p, adds ? QString() : behind.first().id()};
        return;
    }
    if (options->showsGuides()) if (const auto id = guideAt(v, 4)) { drag = Guide{*id}; return; }
    const auto keep = adds ? e->selection() : QSet<QString>();
    e->select(keep);
    drag = Marquee{p, keep};
}

// MARK: The way
bool Gestures::isPlacing() const { return std::holds_alternative<Move>(drag) || std::holds_alternative<Resize>(drag) || std::holds_alternative<End>(drag) || std::holds_alternative<Point>(drag) || std::holds_alternative<Guide>(drag); }
void Gestures::moved(const QPointF &v, Qt::KeyboardModifiers m)
{
    if (!editor() || !isBusy()) return;
    lines->clear(); reading.clear();
    const Pointer to{v, view->toSlide(v), m, m & Qt::ControlModifier || !options->snaps(), 6 / view->scale()};
    // A copy: a gesture may turn into another one on the way.
    const Drag now = drag;
    std::visit([&](const auto &d) { drags(d, to); }, now);
}
void Gestures::drags(const Press &d, const Pointer &to)
{
    if (distance(view->toView(d.at), to.v) <= 3 || grips->movable().isEmpty()) return;
    if (to.keys & Qt::AltModifier) { editor()->duplicate(0); editor()->flush(); }
    const Move move{d.at, editor()->slide(), boundsOf(grips->movable())};
    drag = move;
    drags(move, to);
}
void Gestures::drags(const Marquee &d, const Pointer &to)
{
    const QRectF r = QRectF(d.at, to.p).normalized();
    frame = r;
    auto s = d.keep;
    for (const auto &x : editor()->elements()) if (!x.isHidden() && !x.isLocked()) {
        const QRectF b = boundsOf(x);
        // A frame drawn inside a big object does not mean the object.
        if (b.intersects(r) && !(b.contains(r) && r.width() < b.width() && r.height() < b.height())) s.insert(x.id());
    }
    editor()->select(s);
}
void Gestures::drags(const Move &d, const Pointer &to)
{
    double x = to.p.x() - d.at.x(), y = to.p.y() - d.at.y();
    const bool straight = to.keys & Qt::ShiftModifier;
    if (straight) { if (qAbs(x) > qAbs(y)) y = 0; else x = 0; }
    QSet<QString> ids;
    for (const auto &one : grips->movable()) ids.insert(one.id());
    const auto t = lines->targets(ids);
    if (!to.isFree) {
        const QRectF b = d.box.translated(x, y);
        if (!straight || x != 0) { const auto s = Snapping::hold(Snapping::across(b), t.x, t.grid, to.within); x += s.shift; lines->x = s.lines; }
        if (!straight || y != 0) { const auto s = Snapping::hold(Snapping::down(b), t.y, t.grid, to.within); y += s.shift; lines->y = s.lines; }
    }
    // Whole reading read better; what they happen to meet is shown as well.
    if (lines->x.isEmpty()) { x = std::round(d.box.left() + x) - d.box.left(); lines->x = Snapping::touched(Snapping::across(d.box.translated(x, 0)), t.x); }
    if (lines->y.isEmpty()) { y = std::round(d.box.top() + y) - d.box.top(); lines->y = Snapping::touched(Snapping::down(d.box.translated(0, y)), t.y); }
    ProSlide s = d.was;
    auto list = s.elements();
    for (auto &one : list) if (ids.contains(one.id())) { auto f = one.frame(); f.x += x; f.y += y; one.setFrame(f); }
    s.setElements(list);
    editor()->preview(QStringLiteral("Move"), s);
    reading = QStringLiteral("X %1   Y %2").arg(numbers::text(d.box.left() + x, 1), numbers::text(d.box.top() + y, 1));
}
void Gestures::drags(const Resize &d, const Pointer &to)
{
    auto all = d.was.elements();
    QSet<QString> ids;
    bool locked = true;
    for (const auto &one : all) if (editor()->selection().contains(one.id()) && !one.isLocked() && !one.isHidden()) { ids.insert(one.id()); locked = isAspectLocked(one); }
    const bool one = ids.size() == 1;
    QPointF q = to.p - d.grab;
    const bool ratio = (one ? locked : true) != bool(to.keys & Qt::ShiftModifier);
    const auto &h = d.handle;
    if (!to.isFree && d.turn == 0) {
        const auto t = lines->targets(ids);
        if (h.dx) { const auto s = Snapping::hold({q.x()}, t.x, t.grid, to.within); q.rx() += s.shift; lines->x = s.lines; }
        if (h.dy && !(ratio && h.dx && !lines->x.isEmpty())) { const auto s = Snapping::hold({q.y()}, t.y, t.grid, to.within); q.ry() += s.shift; lines->y = s.lines; }
    }
    QRectF f = geometry::resize(d.box, d.turn, h, q, ratio, to.keys & Qt::AltModifier);
    if (d.turn == 0 && !ratio) { // whole reading read better; edges on a snap line stay on it
        if (lines->x.isEmpty() && h.dx) { if (h.dx > 0) f.setWidth(qMax(1.0, std::round(f.right()) - f.left())); else { const double x = std::round(f.left()); f = QRectF(x, f.top(), qMax(1.0, f.right() - x), f.height()); } }
        if (lines->y.isEmpty() && h.dy) { if (h.dy > 0) f.setHeight(qMax(1.0, std::round(f.bottom()) - f.top())); else { const double y = std::round(f.top()); f = QRectF(f.left(), y, f.width(), qMax(1.0, f.bottom() - y)); } }
    }
    ProSlide s = d.was;
    for (auto &x : all) if (ids.contains(x.id())) { const QRectF r = one ? f : geometry::rescale(rectOf(x), d.box, f); place(x, {r.x(), r.y(), r.width(), r.height()}); }
    s.setElements(all);
    editor()->preview(QStringLiteral("Resize"), s);
    reading = QStringLiteral("%1 × %2").arg(numbers::text(f.width(), 1), numbers::text(f.height(), 1));
}
void Gestures::drags(const Rotate &d, const Pointer &to)
{
    double a = qRadiansToDegrees(std::atan2(to.p.y() - d.center.y(), to.p.x() - d.center.x())) - d.start;
    if (to.keys & Qt::ShiftModifier) a = std::round(a / 15) * 15;
    else if (!to.isFree && qAbs(a - std::round(a / 45) * 45) < 2) a = std::round(a / 45) * 45;
    a = std::fmod(std::fmod(a, 360) + 360, 360);
    a = std::round(a * 10) / 10;
    if (a == 360) a = 0;
    const auto list = grips->movable();
    ProSlide s = d.was;
    if (!list.isEmpty()) editElement(s, list.first().id(), [a](ProElement &x) { x.setRotation(a); });
    editor()->preview(QStringLiteral("Rotate"), s);
    reading = numbers::text(a, 1) + QStringLiteral("°");
}
void Gestures::drags(const End &d, const Pointer &to)
{
    const auto list = grips->movable();
    const auto old = list.isEmpty() ? std::nullopt : element(d.was, list.first().id());
    if (!old || old->path().size() != 2) return;
    const auto other = old->path()[1 - d.index];
    const QPointF fixed = onSlide(*old, other.x, other.y);
    QPointF q = to.p;
    if (to.keys & Qt::ShiftModifier) {
        const QPointF v = q - fixed;
        const double part = qDegreesToRadians(15.0), a = std::round(std::atan2(v.y(), v.x()) / part) * part, len = std::hypot(v.x(), v.y());
        q = fixed + QPointF(std::cos(a), std::sin(a)) * len;
    } else if (!to.isFree) {
        const auto t = lines->targets({old->id()});
        const auto a = Snapping::hold({q.x()}, t.x + QList{fixed.x()}, t.grid, to.within), b = Snapping::hold({q.y()}, t.y + QList{fixed.y()}, t.grid, to.within);
        q += QPointF(a.shift, b.shift); lines->x = a.lines; lines->y = b.lines;
    }
    ProSlide s = d.was;
    editElement(s, old->id(), [&](ProElement &x) { if (d.index == 0) setLine(x, q, fixed); else setLine(x, fixed, q); });
    editor()->preview(QStringLiteral("Move line end"), s);
    reading = numbers::text(distance(q, fixed), 1);
}
void Gestures::drags(const Guide &d, const Pointer &to)
{
    ProSlide s = editor()->slide();
    auto list = guides(s);
    for (auto &g : list) if (g.id == d.id) {
        double at = g.isVertical ? to.p.x() : to.p.y();
        if (!to.isFree) {
            const auto t = lines->targets({});
            auto l = g.isVertical ? t.x : t.y;
            l.removeAll(g.position);
            const auto h = Snapping::hold({at}, l, t.grid, to.within);
            at += h.shift;
            (g.isVertical ? lines->x : lines->y) = h.lines;
        }
        g.position = std::round(at);
        reading = numbers::text(g.position, 1);
        setGuides(s, list);
        editor()->preview(QStringLiteral("Move guide"), s);
        return;
    }
}
void Gestures::drags(const Point &d, const Pointer &to)
{
    QPointF p = to.p;
    if (!to.isFree && d.held.part == OutlineEditing::Held::Point) {
        const auto t = lines->targets({d.id});
        const auto a = Snapping::hold({p.x()}, t.x, t.grid, to.within), b = Snapping::hold({p.y()}, t.y, t.grid, to.within);
        p += QPointF(a.shift, b.shift); lines->x = a.lines; lines->y = b.lines;
    }
    outlines->pull(d.held, p, d.was, d.id, to.keys & Qt::AltModifier);
}

// MARK: The release
void Gestures::up(const QPointF &v)
{
    const Drag was = std::exchange(drag, Drag());
    clear();
    if (!editor()) return;
    if (const auto *d = std::get_if<Press>(&was)) drops(*d);
    else if (std::holds_alternative<Move>(was) || std::holds_alternative<End>(was) || std::holds_alternative<Rotate>(was)) editor()->commit();
    else if (const auto *d = std::get_if<Resize>(&was)) drops(*d);
    else if (const auto *d = std::get_if<Guide>(&was)) drops(*d, v);
    else if (const auto *d = std::get_if<Freehand>(&was)) drops(*d);
    else if (const auto *d = std::get_if<Point>(&was)) outlines->settle(d->id);
}
void Gestures::drops(const Press &d) { if (!d.only.isEmpty() && editor()->selection() != QSet{d.only}) editor()->select({d.only}); }
void Gestures::drops(const Resize &)
{
    // A box that follows its words takes their height back.
    ProSlide s = editor()->slide();
    for (const auto &id : editor()->selection()) editElement(s, id, [](ProElement &x) { settle(x); });
    editor()->preview(QStringLiteral("Resize"), s);
    editor()->commit();
}
void Gestures::drops(const Guide &d, const QPointF &v)
{
    // Dropped back on the ruler or off the canvas: gone.
    if (options->isOnRuler(v) || !view->boundingRect().contains(v)) {
        ProSlide s = editor()->slide();
        auto l = guides(s);
        l.removeIf([&](const ProGuide &g) { return g.id == d.id; });
        setGuides(s, l);
        editor()->preview(QStringLiteral("Remove guide"), s);
    }
    editor()->commit();
}
void Gestures::drops(const Freehand &d)
{
    const auto &l = d.points;
    if (l.size() > 2) {
        const bool closes = distance(view->toView(l.first()), view->toView(l.last())) < 14 && l.size() > 12;
        editor()->insertPath(geometry::smooth(l, 1.5 / view->scale(), closes), closes);
        editor()->commit();
    }
    editor()->setTool(SlideEditor::Tool::Select);
}
void Gestures::stop() { drag = {}; clear(); if (editor()) editor()->cancel(); }

} // namespace amvon::editor
