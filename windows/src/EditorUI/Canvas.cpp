#include "Canvas.h"
#include "Core/Words.h"
#include "Commands.h"
#include "Design/Fonts.h"
#include <QCursor>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QMimeData>
#include <QNativeGestureEvent>
#include <QPainter>
#include <QSettings>
#include <cmath>

namespace amvon::editor {

// MARK: Options
CanvasOptions::CanvasOptions(QObject *parent, bool kept) : QObject(parent), kept(kept)
{
    if (!kept) return;
    const QSettings s;
    const auto on = [&](const char *key, bool v) { return s.value(QStringLiteral("editor/") + QLatin1String(key), v).toBool(); };
    grid = on("grid", false); snap = on("snaps", true); rulers = on("rulers", true); guides = on("guides", true); safe = on("safeArea", false);
    if (const double g = s.value(QStringLiteral("editor/gridStep"), 60).toDouble(); g >= 2) step = g;
}
void CanvasOptions::store(const char *key, const QVariant &v) { if (kept) QSettings().setValue(QStringLiteral("editor/") + QLatin1String(key), v); }
CanvasOptions *CanvasOptions::shared()
{
    static QPointer<CanvasOptions> one;
    if (!one) { one = new CanvasOptions(QCoreApplication::instance(), true); QJSEngine::setObjectOwnership(one, QJSEngine::CppOwnership); }
    return one;
}
CanvasOptions *CanvasOptions::create(QQmlEngine *, QJSEngine *) { return shared(); }

CanvasItem::CanvasItem(QQuickItem *parent) : SlideSurface(parent)
{
    setFlag(ItemAcceptsDrops);
    connect(this, &SlideSurface::editorChanged, this, [this] {
        if (!e) return;
        connect(e, &SlideEditor::zoomRequested, this, [this](double to) { zoom(to); });
        e->setZoom(k);
    });
    setOptions(CanvasOptions::shared());
}
void CanvasItem::setOptions(CanvasOptions *v)
{
    if (o) o->disconnect(this);
    o = v;
    connect(o, &CanvasOptions::changed, this, [this] { refresh(); });
    refresh();
}
void CanvasItem::componentComplete() { SlideSurface::componentComplete(); }
void CanvasItem::refreshed()
{
    if (!e) return;
    if (e->tool() != SlideEditor::Tool::Pen && !draft.isEmpty()) draft.clear();
    if (e->tool() != SlideEditor::Tool::Points) activePoint.reset();
    else if (!e->element(e->pointsOf())) QMetaObject::invokeMethod(e, [ed = e] { if (ed) ed->setTool(SlideEditor::Tool::Select); }, Qt::QueuedConnection);
    showCursor();
}

// MARK: Place and zoom
void CanvasItem::layoutSlide()
{
    if (!isFitted || width() <= 40 || height() <= 40) return;
    const double pad = 28, r = ruler();
    const QRectF area(r + pad, r + pad, width() - r - 2 * pad, height() - r - 2 * pad);
    const QSizeF s = slideSize();
    k = qMax(0.02, qMin(area.width() / s.width(), area.height() / s.height()));
    corner = {std::round(area.center().x() - s.width() * k / 2), std::round(area.center().y() - s.height() * k / 2)};
    if (e) e->setZoom(k);
}
void CanvasItem::zoom(double to, std::optional<QPointF> around)
{
    if (to <= 0) { isFitted = true; refresh(); return; }
    const QPointF p = around.value_or(boundingRect().center()), at = toSlide(p);
    isFitted = false;
    k = qBound(0.05, to, 8.0);
    corner = p - at * k;
    keepInSight();
    if (e) e->setZoom(k);
    refresh();
}
void CanvasItem::pan(const QPointF &d) { isFitted = false; corner += d; keepInSight(); refresh(); }
void CanvasItem::keepInSight()
{
    const QSizeF s = slideSize() * k;
    const double m = 60;
    corner = {qMin(width() - m, qMax(m - s.width(), corner.x())), qMin(height() - m, qMax(m - s.height(), corner.y()))};
}
void CanvasItem::wheelEvent(QWheelEvent *event)
{
    event->accept();
    const bool fine = !event->pixelDelta().isNull();
    const QPointF d = fine ? QPointF(event->pixelDelta()) : QPointF(event->angleDelta()) / 120 * 48;
    if (event->modifiers() & Qt::ControlModifier) { zoom(k * std::exp((d.y() != 0 ? d.y() : d.x()) * (fine ? 0.005 : 0.004)), event->position()); return; }
    if (isFitted && !(event->modifiers() & Qt::AltModifier) && slideRect().width() <= width()) return;
    // Shift turns the wheel sideways; Qt does it itself for Alt.
    pan(event->modifiers() & Qt::ShiftModifier && d.x() == 0 ? QPointF(d.y(), 0) : d);
}
bool CanvasItem::event(QEvent *event)
{
    if (event->type() == QEvent::NativeGesture) {
        auto *g = static_cast<QNativeGestureEvent *>(event);
        if (g->gestureType() == Qt::ZoomNativeGesture) { zoom(k * (1 + g->value()), g->position()); return true; }
    }
    return SlideSurface::event(event);
}

// MARK: Drawing
void CanvasItem::paintLine(QPainter *p, bool vertical, double at, bool dashed) const
{
    const QPointF v = toView({at, at});
    QPainterPath m;
    if (vertical) { m.moveTo(std::round(v.x()) + 0.5, 0); m.lineTo(std::round(v.x()) + 0.5, height()); }
    else { m.moveTo(0, std::round(v.y()) + 0.5); m.lineTo(width(), std::round(v.y()) + 0.5); }
    p->save();
    if (dashed) p->setOpacity(0.6);
    outline(p, m, color("ink"), dashed);
    p->restore();
}
bool CanvasItem::isPlacing() const { return std::holds_alternative<Move>(drag) || std::holds_alternative<Resize>(drag) || std::holds_alternative<End>(drag) || std::holds_alternative<Point>(drag) || std::holds_alternative<Guide>(drag); }
/// The centre of the slide, quietly, and every line that what is dragged is on.
void CanvasItem::paintAlignment(QPainter *p) const
{
    const QRectF slide = slideRect().adjusted(-14, -14, 14, 14), all = boundingRect();
    const QSizeF size = slideSize();
    const auto line = [&](bool vertical, double at, const QRectF &from, bool dashed) {
        const double v = std::round(vertical ? toView({at, 0}).x() : toView({0, at}).y()) + 0.5;
        const QLineF l = vertical ? QLineF(v, from.top(), v, from.bottom()) : QLineF(from.left(), v, from.right(), v);
        // A dark edge keeps it apart from light pictures.
        for (const bool under : {true, false}) {
            QColor c = under ? QColor(Qt::black) : color("guide");
            c.setAlphaF(under ? dashed ? 0.25f : 0.4f : dashed ? 0.55f : 1.f);
            QPen pen(c, under ? 3 : 1);
            pen.setCapStyle(Qt::FlatCap);
            if (dashed) pen.setDashPattern(under ? QList<qreal>{4.0 / 3, 4.0 / 3} : QList<qreal>{4, 4});
            p->setPen(pen);
            p->drawLine(l);
        }
    };
    line(true, size.width() / 2, slide, true); line(false, size.height() / 2, slide, true);
    for (const double x : snapX) line(true, x, all, false);
    for (const double y : snapY) line(false, y, all, false);
}
/// After a step with the arrow keys the lines stay for a moment.
void CanvasItem::showNudge()
{
    const auto list = movable();
    if (list.isEmpty()) return;
    QSet<QString> ids;
    for (const auto &x : list) ids.insert(x.id());
    const QRectF b = boundsOf(list);
    const auto t = targets(ids);
    snapX = Snapping::touched(Snapping::across(b), t.x); snapY = Snapping::touched(Snapping::down(b), t.y);
    nudged.start(900, this);
    touch();
}
void CanvasItem::timerEvent(QTimerEvent *event)
{
    if (event->timerId() != nudged.timerId()) { SlideSurface::timerEvent(event); return; }
    nudged.stop();
    touch();
}
void CanvasItem::paintGrid(QPainter *p, const QRectF &seen) const
{
    double step = o->gridStep();
    while (step * k < 6) step *= 2;
    const QPointF a = toSlide(seen.topLeft()), b = toSlide(seen.bottomRight());
    QList<QLineF> lines;
    for (double i = std::ceil(a.x() / step); i <= b.x() / step; ++i) { const double x = std::round(toView({i * step, 0}).x()) + 0.5; lines.append(QLineF(x, seen.top(), x, seen.bottom())); }
    for (double i = std::ceil(a.y() / step); i <= b.y() / step; ++i) { const double y = std::round(toView({0, i * step}).y()) + 0.5; lines.append(QLineF(seen.left(), y, seen.right(), y)); }
    p->setPen(QPen(color("line2"), 1));
    p->drawLines(lines);
}
void CanvasItem::paintKnob(QPainter *p, const QPointF &at, bool round, bool filled, double size) const
{
    const QRectF r(at.x() - size / 2, at.y() - size / 2, size, size);
    p->setBrush(filled ? color("ink") : QColor(Qt::black));
    p->setPen(QPen(filled ? QColor::fromRgbF(0, 0, 0, 0.6f) : color("ink"), 1));
    if (round) p->drawEllipse(r); else p->drawRoundedRect(r, 2, 2);
}
static QFont smallFont(int size, QFont::Weight weight = QFont::Medium)
{
    QFont f(Fonts::text());
    f.setPixelSize(size); f.setWeight(weight);
    f.setFeature("tnum", 1);
    return f;
}
void CanvasItem::paintChip(QPainter *p, const QString &t, const QPointF &at) const
{
    const QFont f = smallFont(11);
    const QFontMetricsF m(f);
    QRectF r(at.x() + 14, at.y() + 16, m.horizontalAdvance(t) + 16, m.height() + 8);
    r.moveLeft(qMin(r.left(), width() - r.width() - 4)); r.moveTop(qMin(r.top(), height() - r.height() - 4));
    p->setPen(QPen(color("line2"), 1));
    p->setBrush(QColor::fromRgbF(0, 0, 0, 0.85f));
    p->drawRoundedRect(r, r.height() / 2, r.height() / 2);
    p->setPen(color("ink")); p->setFont(f);
    p->drawText(r, Qt::AlignCenter, t);
}
void CanvasItem::paintObjects(QPainter *p) const
{
    const QFont f = smallFont(10);
    const QFontMetricsF m(f);
    p->setFont(f);
    auto *typing = e->typing();
    for (const auto &one : e->elements()) {
        if (one.isHidden()) continue;
        const QRectF v = placement().mapRect(boundsOf(one));
        // Names the live source over an object whose words come from somewhere else.
        if (const auto l = links::kind(one); l && !(typing && typing->id == one.id())) {
            const QString t = links::title(*l);
            const QRectF r(v.left(), v.top(), qMin(m.horizontalAdvance(t) + 10, qMax(v.width(), 30.0)), m.height() + 4);
            p->fillRect(r, QColor::fromRgbF(0, 0, 0, 0.75f));
            p->setPen(color("ink"));
            p->drawText(r.adjusted(5, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, t);
        }
        if (TextLayout::overflows(one)) {
            const QString t = QStringLiteral("Text is cut off");
            const double w = m.horizontalAdvance(t) + 10, h = m.height() + 4;
            const QRectF r(qMax(v.left(), v.right() - w), v.bottom() - h, w, h);
            p->fillRect(r, QColor::fromRgbF(0, 0, 0, 0.8f));
            p->setPen(color("warn"));
            p->drawText(r, Qt::AlignCenter, t);
        }
    }
    const auto frame = [&](const ProElement &one, bool dashed) { QPainterPath r; r.addRect(rectOf(one)); outline(p, (placed(one) * placement()).map(r), color("ink"), dashed); };
    if (typing) { if (const auto *one = e->element(typing->id)) frame(*one, true); return; }
    for (const auto &one : e->selected()) frame(one, one.isLocked() || one.isHidden());
    if (e->tool() == SlideEditor::Tool::Points) return;
    for (const auto &[h, at] : handles()) paintKnob(p, at);
    if (const auto at = rotationKnob()) paintKnob(p, *at, true);
}
void CanvasItem::paintPaths(QPainter *p) const
{
    const QColor ink = color("ink");
    if (!draft.isEmpty()) {
        auto pts = draft;
        if (!isBusy() && e->tool() == SlideEditor::Tool::Pen) { const auto at = toSlide(pointer); pts.append(editor::corner(at.x(), at.y())); }
        outline(p, placement().map(SlideRenderer::path(pts, false, QRectF(0, 0, 1, 1))), ink, false, 1.5);
        for (qsizetype i = 0; i < draft.size(); ++i) paintKnob(p, toView({draft[i].x, draft[i].y}), true, i == 0, 7);
    }
    if (const auto *d = std::get_if<Freehand>(&drag); d && d->points.size() > 1) {
        QPainterPath m(toView(d->points.first()));
        for (const auto &q : d->points) m.lineTo(toView(q));
        outline(p, m, ink, false, 1.5);
    }
    if (e->tool() != SlideEditor::Tool::Points) return;
    const auto *one = e->element(e->pointsOf());
    if (!one) return;
    outline(p, (placed(*one) * placement()).map(SlideRenderer::path(*one, rectOf(*one))), ink);
    const auto pts = one->path();
    for (qsizetype i = 0; i < pts.size(); ++i) {
        const auto &q = pts[i];
        const QPointF at = toView(onSlide(*one, q.x, q.y));
        const bool active = activePoint == int(i);
        if (active) for (const QPointF &h : {QPointF(q.inX, q.inY), QPointF(q.outX, q.outY)}) if (h.x() != q.x || h.y() != q.y) {
            const QPointF v = toView(onSlide(*one, h.x(), h.y()));
            QPainterPath m(at);
            m.lineTo(v);
            outline(p, m, ink);
            paintKnob(p, v, true, false, 7);
        }
        paintKnob(p, at, q.isCurved(), active, 8);
    }
}
void CanvasItem::paintRulers(QPainter *p) const
{
    const double w = ruler();
    p->fillRect(QRectF(0, 0, width(), w), color("panel")); p->fillRect(QRectF(0, 0, w, height()), color("panel"));
    p->fillRect(QRectF(w, w - 1, width(), 1), color("line")); p->fillRect(QRectF(w - 1, w, 1, height()), color("line"));
    double step = 5000;
    for (const double s : {10., 20., 50., 100., 200., 500., 1000., 2000.}) if (s * k >= 52) { step = s; break; }
    const double minor = step / 5;
    const QFont f = smallFont(9, QFont::Normal);
    const QFontMetricsF m(f);
    p->setFont(f);
    const auto ticks = [&](bool vertical) {
        const double from = vertical ? toSlide({0, w}).y() : toSlide({w, 0}).x(), to = vertical ? toSlide({0, height()}).y() : toSlide({width(), 0}).x();
        for (double i = std::ceil(from / minor); i <= to / minor; ++i) {
            const double v = i * minor, at = vertical ? toView({0, v}).y() : toView({v, 0}).x();
            const bool big = int(i) % 5 == 0;
            const double len = big ? 6 : 3;
            p->fillRect(vertical ? QRectF(w - len - 1, at, len, 1) : QRectF(at, w - len - 1, 1, len), color(big ? "ink4" : "line2"));
            if (!big) continue;
            const QString t = QString::number(qRound(v));
            p->setPen(color("ink3"));
            if (vertical) { p->save(); p->translate(1, at + 3 + m.horizontalAdvance(t)); p->rotate(-90); p->drawText(QPointF(0, m.ascent()), t); p->restore(); }
            else p->drawText(QPointF(at + 3, 1 + m.ascent()), t);
        }
    };
    p->save(); p->setClipRect(QRectF(w, 0, width() - w, w)); ticks(false); p->restore();
    p->save(); p->setClipRect(QRectF(0, w, w, height() - w)); ticks(true); p->restore();
    p->fillRect(QRectF(0, 0, w, w), color("panel"));
    if (!o->showsGuides() || !e || !e->hasSlide()) return;
    for (const auto &g : guides(e->slide())) {
        const QPointF v = toView({g.position, g.position}), at = g.isVertical ? QPointF(v.x(), w - 5) : QPointF(w - 5, v.y());
        if ((g.isVertical ? at.x() : at.y()) > w) paintKnob(p, at, true, true, 7);
    }
}
void CanvasItem::paintOver(QPainter *p)
{
    const QRectF r = slideRect(), seen = r.intersected(boundingRect());
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(color("line2"), 1));
    p->drawRect(r.adjusted(-0.5, -0.5, 0.5, 0.5));
    if (e && e->hasSlide()) {
        paintWords(p);
        if (o->showsGrid()) paintGrid(p, seen);
        if (o->showsSafeArea()) for (const double part : {0.05, 0.1}) {
            // What old televisions and projectors cut off: action within 90 %, words within 80 %.
            QPainterPath m;
            m.addRect(QRectF(std::round(r.x() + r.width() * part) + 0.5, std::round(r.y() + r.height() * part) + 0.5, std::round(r.width() * (1 - 2 * part)), std::round(r.height() * (1 - 2 * part))));
            p->save(); p->setOpacity(0.6); outline(p, m, color("ink"), part > 0.06); p->restore();
        }
        if (o->showsGuides()) for (const auto &g : guides(e->slide())) paintLine(p, g.isVertical, g.position, true);
        paintObjects(p);
        if (isPlacing() || nudged.isActive()) paintAlignment(p);
        if (marquee) { const QRectF v = placement().mapRect(*marquee); p->fillRect(v, color("hover")); QPainterPath m; m.addRect(v); outline(p, m, color("ink")); }
        paintPaths(p);
    }
    if (o->showsRulers()) paintRulers(p);
    if (!readout.isEmpty()) paintChip(p, readout, pointer);
}

// MARK: Handles
QList<ProElement> CanvasItem::movable() const { auto l = e ? e->selected() : QList<ProElement>(); l.removeIf([](const ProElement &x) { return x.isLocked() || x.isHidden(); }); return l; }
QList<std::pair<Handle, QPointF>> CanvasItem::handles() const
{
    QList<std::pair<Handle, QPointF>> out;
    if (!e || e->typing() || e->tool() != SlideEditor::Tool::Select) return out;
    const auto list = movable();
    if (list.isEmpty()) return out;
    if (list.size() == 1) {
        const auto &one = list.first();
        if (isLine(one)) { const auto pts = one.path(); for (int i = 0; i < 2; ++i) out.append({Handle{i ? 2 : -2, 0}, toView(onSlide(one, pts[i].x, pts[i].y))}); return out; }
        const bool isSmall = qMin(one.frame().width, one.frame().height) * k < 24;
        const auto t = placed(one);
        for (const auto &h : Handle::all()) if (!isSmall || (h.dx && h.dy)) out.append({h, toView(t.map(h.in(rectOf(one))))});
        return out;
    }
    const QRectF box = boundsOf(list);
    for (const auto &h : Handle::all()) if (h.dx && h.dy) out.append({h, toView(h.in(box))});
    return out;
}
std::optional<QPointF> CanvasItem::rotationKnob() const
{
    if (!e || e->typing() || e->tool() != SlideEditor::Tool::Select) return std::nullopt;
    const auto list = movable();
    if (list.size() != 1 || isLine(list.first())) return std::nullopt;
    const QRectF r = rectOf(list.first());
    return toView(r.center() + turned({0, -(r.height() / 2 + 22 / k)}, list.first().rotation()));
}

// MARK: Mouse
QList<ProElement> CanvasItem::under(const QPointF &v) const
{
    QList<ProElement> out;
    const QPointF p = toSlide(v);
    if (e) for (auto i = e->elements().size() - 1; i >= 0; --i) if (const auto &x = e->elements()[i]; !x.isHidden() && covers(x, p, 5 / k)) out.append(x);
    return out;
}
std::optional<ProElement> CanvasItem::hit(const QPointF &v) const
{
    auto l = under(v);
    l.removeIf([](const ProElement &x) { return x.isLocked(); });
    for (const auto &x : l) if (e->selection().contains(x.id())) return x;
    return l.isEmpty() ? std::nullopt : std::optional(l.first());
}
void CanvasItem::down(const QPointF &v, int clicks, Qt::KeyboardModifiers m)
{
    if (!e || !e->hasSlide()) return;
    pointer = v;
    const QPointF p = toSlide(v);
    if (o->showsRulers() && (v.x() < ruler() || v.y() < ruler())) { pressRuler(v); return; }
    if (e->typing()) { if (typingPress(v, clicks, m)) return; e->endTyping(); }
    switch (e->tool()) {
    case SlideEditor::Tool::Freehand: drag = Freehand{{p}}; return;
    case SlideEditor::Tool::Pen:
        if (clicks > 1) { finishPen(false); return; }
        if (draft.size() > 1 && distance(toView({draft.first().x, draft.first().y}), v) < 9) { finishPen(true); return; }
        draft.append(editor::corner(p.x(), p.y()));
        drag = Pen{};
        touch();
        return;
    case SlideEditor::Tool::Points: if (points(e->pointsOf(), v, clicks)) return; break;
    case SlideEditor::Tool::Select: break;
    }
    if (clicks == 1) {
        const auto list = movable();
        if (const auto knob = rotationKnob(); knob && distance(*knob, v) < 9) {
            const QPointF c = rectOf(list.first()).center();
            drag = Rotate{e->slide(), c, qRadiansToDegrees(std::atan2(p.y() - c.y(), p.x() - c.x())) - list.first().rotation()};
            return;
        }
        const auto all = handles();
        const std::pair<Handle, QPointF> *best = nullptr;
        for (const auto &h : all) if (const double away = distance(h.second, v); away < 9 && (!best || away < distance(best->second, v))) best = &h;
        if (best) {
            const Handle h = best->first;
            if (qAbs(h.dx) == 2) { drag = End{h.dx < 0 ? 0 : 1, e->slide()}; return; }
            const bool one = list.size() == 1;
            const QRectF box = one ? rectOf(list.first()) : boundsOf(list);
            drag = Resize{h, p - (one ? placed(list.first()).map(h.in(box)) : h.in(box)), e->slide(), box, one ? list.first().rotation() : 0};
            return;
        }
    }
    if (clicks > 2) return;
    auto behind = under(v);
    behind.removeIf([](const ProElement &x) { return x.isLocked(); });
    // What is seen on top is meant. With Ctrl it is what the first click reached behind it.
    if (clicks == 2 && !behind.isEmpty()) {
        const ProElement x = m & Qt::ControlModifier ? *hit(v) : behind.first();
        if (shape(x).kind == ProShape::Kind::Custom && !isTextBox(x)) { e->select({x.id()}); e->setTool(SlideEditor::Tool::Points, x.id()); touch(); }
        else {
            e->beginTyping(x.id());
            // The caret stands where the click was, and dragging on selects from there.
            if (e->typing() && !typingPress(v, 1, {})) { const int at = positionAt(v); e->typing()->select(at, at); }
        }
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
    if (const auto x = hit(v)) {
        const bool on = e->selection().contains(x->id());
        if (adds) { auto s = e->selection(); if (on) s.remove(x->id()); else s.insert(x->id()); e->select(s); if (on) { drag = {}; return; } }
        else if (!on) e->select({x->id()});
        // A click that does not become a drag chooses what lies on top.
        drag = Press{p, adds ? QString() : behind.first().id()};
        return;
    }
    if (o->showsGuides()) for (const auto &g : guides(e->slide())) if (qAbs(g.isVertical ? v.x() - toView({g.position, 0}).x() : v.y() - toView({0, g.position}).y()) < 4) { drag = Guide{g.id}; return; }
    const auto keep = adds ? e->selection() : QSet<QString>();
    e->select(keep);
    drag = Marquee{p, keep};
}
void CanvasItem::pressRuler(const QPointF &v)
{
    const double w = ruler();
    if (!o->showsGuides() || (v.x() < w && v.y() < w)) return;
    // Take a guide by its knob, or pull out a new one: from the top ruler a horizontal one, from the left a vertical one.
    const bool top = v.y() < w;
    for (const auto &g : guides(e->slide())) if (g.isVertical == top && qAbs(top ? v.x() - toView({g.position, 0}).x() : v.y() - toView({0, g.position}).y()) < 6) { drag = Guide{g.id}; return; }
    e->endTyping();
    const QPointF p = toSlide(v);
    ProGuide g;
    g.isVertical = !top; g.position = top ? p.y() : p.x();
    ProSlide s = e->slide();
    setGuides(s, guides(s) + QList{g});
    drag = Guide{g.id};
    e->preview(QStringLiteral("Add guide"), s);
}
Snapping CanvasItem::targets(const QSet<QString> &without) const
{
    Snapping t(slideSize());
    for (const auto &x : e->elements()) if (!without.contains(x.id()) && !x.isHidden()) t.add(boundsOf(x));
    if (o->showsGuides()) for (const auto &g : guides(e->slide())) (g.isVertical ? t.x : t.y).append(g.position);
    if (o->showsGrid()) t.grid = o->gridStep();
    return t;
}
void CanvasItem::moved(const QPointF &v, Qt::KeyboardModifiers m)
{
    pointer = v;
    if (!e || std::holds_alternative<std::monostate>(drag)) return;
    const QPointF p = toSlide(v);
    snapX.clear(); snapY.clear(); readout.clear();
    // A copy: a gesture may turn into another one on the way.
    const Drag now = drag;
    const bool isFree = m & Qt::ControlModifier || !o->snaps();
    std::visit([&](const auto &d) {
        using D = std::decay_t<decltype(d)>;
        if constexpr (std::is_same_v<D, Pen>) drawsPen(v, p);
        else if constexpr (!std::is_same_v<D, std::monostate>) drags(d, v, p, m, isFree, 6 / k);
    }, now);
    touch();
}
void CanvasItem::drags(const Pan &d, const QPointF &v, const QPointF &, Qt::KeyboardModifiers, bool, double) { isFitted = false; corner = d.was + (v - d.at); keepInSight(); refresh(); }
void CanvasItem::drags(const Press &d, const QPointF &v, const QPointF &, Qt::KeyboardModifiers m, bool, double)
{
    if (distance(toView(d.at), v) <= 3 || movable().isEmpty()) return;
    if (m & Qt::AltModifier) { e->duplicate(0); e->flush(); }
    drag = Move{d.at, e->slide(), boundsOf(movable())};
    moved(v, m);
}
void CanvasItem::drags(const Marquee &d, const QPointF &, const QPointF &p, Qt::KeyboardModifiers, bool, double)
{
    const QRectF r = QRectF(d.at, p).normalized();
    marquee = r;
    auto s = d.keep;
    for (const auto &x : e->elements()) if (!x.isHidden() && !x.isLocked()) {
        const QRectF b = boundsOf(x);
        // A frame drawn inside a big object does not mean the object.
        if (b.intersects(r) && !(b.contains(r) && r.width() < b.width() && r.height() < b.height())) s.insert(x.id());
    }
    e->select(s);
}
void CanvasItem::drags(const Move &d, const QPointF &, const QPointF &p, Qt::KeyboardModifiers m, bool isFree, double within)
{
    double x = p.x() - d.at.x(), y = p.y() - d.at.y();
    const bool straight = m & Qt::ShiftModifier;
    if (straight) { if (qAbs(x) > qAbs(y)) y = 0; else x = 0; }
    QSet<QString> ids;
    for (const auto &one : movable()) ids.insert(one.id());
    const auto t = targets(ids);
    if (!isFree) {
        const QRectF b = d.box.translated(x, y);
        if (!straight || x != 0) { const auto s = Snapping::hold(Snapping::across(b), t.x, t.grid, within); x += s.shift; snapX = s.lines; }
        if (!straight || y != 0) { const auto s = Snapping::hold(Snapping::down(b), t.y, t.grid, within); y += s.shift; snapY = s.lines; }
    }
    // Whole numbers read better; what they happen to meet is shown as well.
    if (snapX.isEmpty()) { x = std::round(d.box.left() + x) - d.box.left(); snapX = Snapping::touched(Snapping::across(d.box.translated(x, 0)), t.x); }
    if (snapY.isEmpty()) { y = std::round(d.box.top() + y) - d.box.top(); snapY = Snapping::touched(Snapping::down(d.box.translated(0, y)), t.y); }
    ProSlide s = d.was;
    auto list = s.elements();
    for (auto &one : list) if (ids.contains(one.id())) { auto f = one.frame(); f.x += x; f.y += y; one.setFrame(f); }
    s.setElements(list);
    e->preview(QStringLiteral("Move"), s);
    readout = QStringLiteral("X %1   Y %2").arg(numbers::text(d.box.left() + x, 1), numbers::text(d.box.top() + y, 1));
}
void CanvasItem::drags(const Resize &d, const QPointF &, const QPointF &p, Qt::KeyboardModifiers m, bool isFree, double within)
{
    auto all = d.was.elements();
    QSet<QString> ids;
    bool locked = true;
    for (const auto &one : all) if (e->selection().contains(one.id()) && !one.isLocked() && !one.isHidden()) { ids.insert(one.id()); locked = isAspectLocked(one); }
    const bool one = ids.size() == 1;
    QPointF q = p - d.grab;
    const bool ratio = (one ? locked : true) != bool(m & Qt::ShiftModifier);
    const auto &h = d.handle;
    if (!isFree && d.turn == 0) {
        const auto t = targets(ids);
        if (h.dx) { const auto s = Snapping::hold({q.x()}, t.x, t.grid, within); q.rx() += s.shift; snapX = s.lines; }
        if (h.dy && !(ratio && h.dx && !snapX.isEmpty())) { const auto s = Snapping::hold({q.y()}, t.y, t.grid, within); q.ry() += s.shift; snapY = s.lines; }
    }
    QRectF f = geometry::resize(d.box, d.turn, h, q, ratio, m & Qt::AltModifier);
    if (d.turn == 0 && !ratio) { // whole numbers read better; edges on a snap line stay on it
        if (snapX.isEmpty() && h.dx) { if (h.dx > 0) f.setWidth(qMax(1.0, std::round(f.right()) - f.left())); else { const double x = std::round(f.left()); f = QRectF(x, f.top(), qMax(1.0, f.right() - x), f.height()); } }
        if (snapY.isEmpty() && h.dy) { if (h.dy > 0) f.setHeight(qMax(1.0, std::round(f.bottom()) - f.top())); else { const double y = std::round(f.top()); f = QRectF(f.left(), y, f.width(), qMax(1.0, f.bottom() - y)); } }
    }
    ProSlide s = d.was;
    for (auto &x : all) if (ids.contains(x.id())) { const QRectF to = one ? f : geometry::rescale(rectOf(x), d.box, f); place(x, {to.x(), to.y(), to.width(), to.height()}); }
    s.setElements(all);
    e->preview(QStringLiteral("Resize"), s);
    readout = QStringLiteral("%1 × %2").arg(numbers::text(f.width(), 1), numbers::text(f.height(), 1));
}
void CanvasItem::drags(const Rotate &d, const QPointF &, const QPointF &p, Qt::KeyboardModifiers m, bool isFree, double)
{
    double a = qRadiansToDegrees(std::atan2(p.y() - d.center.y(), p.x() - d.center.x())) - d.start;
    if (m & Qt::ShiftModifier) a = std::round(a / 15) * 15;
    else if (!isFree && qAbs(a - std::round(a / 45) * 45) < 2) a = std::round(a / 45) * 45;
    a = std::fmod(std::fmod(a, 360) + 360, 360);
    a = std::round(a * 10) / 10;
    if (a == 360) a = 0;
    const auto list = movable();
    ProSlide s = d.was;
    if (!list.isEmpty()) editElement(s, list.first().id(), [a](ProElement &x) { x.setRotation(a); });
    e->preview(QStringLiteral("Rotate"), s);
    readout = numbers::text(a, 1) + QStringLiteral("°");
}
void CanvasItem::drags(const End &d, const QPointF &, const QPointF &p, Qt::KeyboardModifiers m, bool isFree, double within)
{
    const auto list = movable();
    const auto old = list.isEmpty() ? std::nullopt : element(d.was, list.first().id());
    if (!old || old->path().size() != 2) return;
    const auto other = old->path()[1 - d.index];
    const QPointF fixed = onSlide(*old, other.x, other.y);
    QPointF q = p;
    if (m & Qt::ShiftModifier) {
        const QPointF v = q - fixed;
        const double part = qDegreesToRadians(15.0), a = std::round(std::atan2(v.y(), v.x()) / part) * part, len = std::hypot(v.x(), v.y());
        q = fixed + QPointF(std::cos(a), std::sin(a)) * len;
    } else if (!isFree) {
        const auto t = targets({old->id()});
        const auto a = Snapping::hold({q.x()}, t.x + QList{fixed.x()}, t.grid, within), b = Snapping::hold({q.y()}, t.y + QList{fixed.y()}, t.grid, within);
        q += QPointF(a.shift, b.shift); snapX = a.lines; snapY = b.lines;
    }
    ProSlide s = d.was;
    editElement(s, old->id(), [&](ProElement &x) { if (d.index == 0) setLine(x, q, fixed); else setLine(x, fixed, q); });
    e->preview(QStringLiteral("Move line end"), s);
    readout = numbers::text(distance(q, fixed), 1);
}
void CanvasItem::drags(const Guide &d, const QPointF &, const QPointF &p, Qt::KeyboardModifiers, bool isFree, double within)
{
    ProSlide s = e->slide();
    auto list = guides(s);
    for (auto &g : list) if (g.id == d.id) {
        double at = g.isVertical ? p.x() : p.y();
        if (!isFree) {
            const auto t = targets({});
            auto l = g.isVertical ? t.x : t.y;
            l.removeAll(g.position);
            const auto h = Snapping::hold({at}, l, t.grid, within);
            at += h.shift;
            (g.isVertical ? snapX : snapY) = h.lines;
        }
        g.position = std::round(at);
        readout = numbers::text(g.position, 1);
        setGuides(s, list);
        e->preview(QStringLiteral("Move guide"), s);
        return;
    }
}
void CanvasItem::drawsPen(const QPointF &v, const QPointF &p)
{
    if (draft.isEmpty()) return;
    auto &d = draft.last();
    if (distance(toView({d.x, d.y}), v) <= 4) return;
    d.outX = p.x(); d.outY = p.y(); d.inX = 2 * d.x - p.x(); d.inY = 2 * d.y - p.y();
}
void CanvasItem::drags(const Freehand &d, const QPointF &, const QPointF &p, Qt::KeyboardModifiers, bool, double) { drag = Freehand{d.points + QList{p}}; }
void CanvasItem::drags(const Point &d, const QPointF &, const QPointF &p, Qt::KeyboardModifiers m, bool isFree, double within)
{
    const auto x = element(d.was, d.id);
    if (!x) return;
    auto pts = x->path();
    if (d.index >= pts.size()) return;
    QPointF t = p;
    if (!isFree && d.part == 0) {
        const auto g = targets({d.id});
        const auto a = Snapping::hold({t.x()}, g.x, g.grid, within), b = Snapping::hold({t.y()}, g.y, g.grid, within);
        t += QPointF(a.shift, b.shift); snapX = a.lines; snapY = b.lines;
    }
    const QPointF u = inOutline(*x, t);
    auto &q = pts[d.index];
    const bool alone = m & Qt::AltModifier;
    if (d.part == 0) { const double dx = u.x() - q.x, dy = u.y() - q.y; q = mapped(q, [=](double a, double b) { return QPointF(a + dx, b + dy); }); }
    else if (d.part == 1) { q.inX = u.x(); q.inY = u.y(); if (!alone) { q.outX = 2 * q.x - u.x(); q.outY = 2 * q.y - u.y(); } }
    else { q.outX = u.x(); q.outY = u.y(); if (!alone) { q.inX = 2 * q.x - u.x(); q.inY = 2 * q.y - u.y(); } }
    ProSlide s = d.was;
    editElement(s, d.id, [&](ProElement &one) { setPath(one, pts, isPathClosed(*x)); });
    e->preview(QStringLiteral("Move point"), s);
}
void CanvasItem::up(const QPointF &v, Qt::KeyboardModifiers)
{
    const Drag was = std::exchange(drag, Drag());
    marquee.reset(); snapX.clear(); snapY.clear(); readout.clear();
    if (!e) return;
    if (const auto *d = std::get_if<Press>(&was)) { if (!d->only.isEmpty() && e->selection() != QSet{d->only}) e->select({d->only}); }
    else if (std::holds_alternative<Move>(was) || std::holds_alternative<End>(was) || std::holds_alternative<Rotate>(was)) e->commit();
    else if (std::holds_alternative<Resize>(was)) {
        // A box that follows its words takes their height back.
        ProSlide s = e->slide();
        for (const auto &id : e->selection()) editElement(s, id, [](ProElement &x) { settle(x); });
        e->preview(QStringLiteral("Resize"), s);
        e->commit();
    } else if (const auto *d = std::get_if<Guide>(&was)) {
        // Dropped back on the ruler or off the canvas: gone.
        if (v.x() < ruler() || v.y() < ruler() || !boundingRect().contains(v)) {
            ProSlide s = e->slide();
            auto l = guides(s);
            l.removeIf([&](const ProGuide &g) { return g.id == d->id; });
            setGuides(s, l);
            e->preview(QStringLiteral("Remove guide"), s);
        }
        e->commit();
    } else if (const auto *d = std::get_if<Freehand>(&was)) {
        const auto &l = d->points;
        if (l.size() > 2) {
            const bool closes = distance(toView(l.first()), toView(l.last())) < 14 && l.size() > 12;
            e->insertPath(geometry::smooth(l, 1.5 / k, closes), closes);
            e->commit();
        }
        e->setTool(SlideEditor::Tool::Select);
    } else if (const auto *d = std::get_if<Point>(&was)) {
        if (const auto *x = e->element(d->id)) { ProSlide s = e->slide(); const auto pts = x->path(); const bool closed = isPathClosed(*x); editElement(s, d->id, [&](ProElement &one) { reshape(one, pts, closed); }); e->preview(QStringLiteral("Move point"), s); }
        e->commit();
    }
    touch();
}
void CanvasItem::stopDragging() { drag = {}; marquee.reset(); snapX.clear(); snapY.clear(); readout.clear(); if (e) e->cancel(); touch(); }

// MARK: Points of an outline
void CanvasItem::finishPen(bool closed)
{
    const auto pts = std::exchange(draft, {});
    drag = {};
    e->insertPath(pts, closed);
    e->commit();
    e->setTool(SlideEditor::Tool::Select);
}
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
std::optional<CanvasItem::Near> CanvasItem::nearest(const ProElement &x, const QPointF &v) const
{
    const auto pts = x.path();
    std::optional<Near> best;
    const auto count = isPathClosed(x) ? pts.size() : pts.size() - 1;
    for (qsizetype i = 0; i < count; ++i) for (int n = 1; n < 24; ++n) {
        const double t = n / 24.0;
        const auto m = bezier(pts[i], pts[(i + 1) % pts.size()], t).middle;
        const double away = distance(toView(onSlide(x, m.x, m.y)), v);
        if (away < (best ? best->away : 10)) best = Near{int(i), t, away};
    }
    return best;
}
bool CanvasItem::points(const QString &id, const QPointF &v, int clicks)
{
    const auto *found = e->element(id);
    if (!found) return false;
    const ProElement x = *found;
    auto pts = x.path();
    const auto at = [&](double a, double b) { return toView(onSlide(x, a, b)); };
    if (activePoint && *activePoint < pts.size()) {
        const auto &q = pts[*activePoint];
        const std::pair<int, QPointF> ends[]{{1, {q.inX, q.inY}}, {2, {q.outX, q.outY}}};
        for (const auto &[part, h] : ends) if ((h.x() != q.x || h.y() != q.y) && distance(at(h.x(), h.y()), v) < 8) { drag = Point{*activePoint, part, e->slide(), id}; return true; }
    }
    int best = -1;
    for (int i = 0; i < pts.size(); ++i) if (const double away = distance(at(pts[i].x, pts[i].y), v); away < 9 && (best < 0 || away < distance(at(pts[best].x, pts[best].y), v))) best = i;
    if (best >= 0) {
        activePoint = best;
        if (clicks == 2) toggleCurve(best); else drag = Point{best, 0, e->slide(), id};
        touch();
        return true;
    }
    const auto within = nearest(x, v);
    if (clicks == 2 && within) {
        const auto j = (within->index + 1) % pts.size();
        const auto c = bezier(pts[within->index], pts[j], within->t);
        pts[within->index] = c.a; pts[j] = c.b; pts.insert(within->index + 1, c.middle);
        activePoint = within->index + 1;
        e->apply(QStringLiteral("Add point"), [&](ProSlide &s) { editElement(s, id, [&](ProElement &one) { setPath(one, pts, isPathClosed(x)); }); });
        e->commit();
        return true;
    }
    if (within) return true;
    if (const auto other = hit(v); !other || other->id() != id) { e->setTool(SlideEditor::Tool::Select); return false; }
    return true;
}
void CanvasItem::toggleCurve(int i)
{
    const auto *x = e->element(e->pointsOf());
    if (!x || i >= x->path().size()) return;
    auto pts = x->path();
    const auto n = pts.size();
    const auto p = pts[i];
    const bool curved = p.isCurved(), closed = isPathClosed(*x);
    if (curved) pts[i] = editor::corner(p.x, p.y);
    else { const auto &a = pts[(i - 1 + n) % n], &b = pts[(i + 1) % n]; const double dx = (b.x - a.x) / 6, dy = (b.y - a.y) / 6; pts[i] = {p.x, p.y, p.x - dx, p.y - dy, p.x + dx, p.y + dy}; }
    e->apply(curved ? QStringLiteral("Straighten point") : QStringLiteral("Curve point"), [&](ProSlide &s) { editElement(s, e->pointsOf(), [&](ProElement &one) { reshape(one, pts, closed); }); });
    e->commit();
}
bool CanvasItem::deletePoint()
{
    const auto *x = e->tool() == SlideEditor::Tool::Points ? e->element(e->pointsOf()) : nullptr;
    if (!x || !activePoint || x->path().size() <= 2 || *activePoint >= x->path().size()) return false;
    auto pts = x->path();
    pts.removeAt(*activePoint);
    activePoint.reset();
    const bool closed = isPathClosed(*x);
    e->apply(QStringLiteral("Delete point"), [&](ProSlide &s) { editElement(s, e->pointsOf(), [&](ProElement &one) { reshape(one, pts, closed); }); });
    e->commit();
    return true;
}

// MARK: Events
void CanvasItem::mousePressEvent(QMouseEvent *event)
{
    event->accept();
    // A number still being typed beside the canvas goes to the objects it was meant for, as a step of its own.
    forceActiveFocus(Qt::MouseFocusReason);
    if (e) e->flush();
    const QPointF v = event->position();
    if (event->button() == Qt::MiddleButton) { drag = Pan{v, corner}; setCursor(Qt::ClosedHandCursor); return; }
    if (!e || !e->hasSlide()) return;
    if (event->button() == Qt::RightButton) {
        if (e->typing()) {
            if (covers(e->typing()->element(), toSlide(v), 0)) {
                const int at = positionAt(v);
                if (!e->typing()->hasSelection() || at < e->typing()->selectionStart() || at > e->typing()->selectionStart() + e->typing()->selectionLength()) e->typing()->select(at, at);
                emit menuWanted(v, {});
                return;
            }
            e->endTyping();
        }
        const auto below = under(v);
        if (const auto h = hit(v)) { if (!e->selection().contains(h->id())) e->select({h->id()}); } else e->select({});
        emit menuWanted(v, commands::contextMenu(e, below));
        return;
    }
    if (event->button() == Qt::LeftButton) down(v, countClicks(v, ulong(event->timestamp())), event->modifiers());
}
void CanvasItem::mouseMoveEvent(QMouseEvent *event)
{
    event->accept();
    pointer = event->position();
    if (isSelecting) typingDrag(pointer); else moved(pointer, event->modifiers());
}
void CanvasItem::mouseReleaseEvent(QMouseEvent *event)
{
    event->accept();
    if (isSelecting) { isSelecting = false; return; }
    if (std::holds_alternative<Pan>(drag)) { drag = {}; showCursor(); refresh(); return; }
    if (event->button() == Qt::LeftButton) up(event->position(), event->modifiers());
    showCursor();
}
void CanvasItem::mouseUngrabEvent() { SlideSurface::mouseUngrabEvent(); if (isBusy()) stopDragging(); }
void CanvasItem::hoverMoveEvent(QHoverEvent *event)
{
    pointer = event->position();
    if (e && e->tool() == SlideEditor::Tool::Pen && !draft.isEmpty()) touch();
    showCursor();
}
void CanvasItem::showCursor()
{
    if (!e || !window()) return;
    const auto shape = [&]() -> Qt::CursorShape {
        if (o->showsRulers() && (pointer.x() < ruler() || pointer.y() < ruler())) return pointer.x() < ruler() ? Qt::SizeHorCursor : Qt::SizeVerCursor;
        if (e->tool() == SlideEditor::Tool::Pen || e->tool() == SlideEditor::Tool::Freehand) return Qt::CrossCursor;
        if (e->typing() && covers(e->typing()->element(), toSlide(pointer), 0)) return Qt::IBeamCursor;
        if (const auto r = rotationKnob(); r && distance(*r, pointer) < 9) return Qt::PointingHandCursor;
        for (const auto &[h, at] : handles()) if (distance(at, pointer) < 9) {
            if (qAbs(h.dx) == 2) return Qt::CrossCursor;
            // The arrows follow the way the object is turned.
            const auto l = movable();
            const double angle = qRadiansToDegrees(std::atan2(double(h.dy), double(h.dx))) + (l.size() == 1 ? l.first().rotation() : 0);
            switch (int(std::round(std::fmod(angle + 720, 180) / 45)) % 4) { case 0: return Qt::SizeHorCursor; case 1: return Qt::SizeFDiagCursor; case 2: return Qt::SizeVerCursor; default: return Qt::SizeBDiagCursor; }
        }
        return Qt::ArrowCursor;
    }();
    if (cursor().shape() != shape) setCursor(shape);
}
void CanvasItem::keyPressEvent(QKeyEvent *event)
{
    if (e && e->typing()) { event->setAccepted(typingKey(event)); return; }
    const auto m = event->modifiers() & ~(Qt::KeypadModifier | Qt::GroupSwitchModifier);
    if (m & Qt::ControlModifier && !(m & Qt::AltModifier)) {
        // By the place of the key, so it works with every alphabet.
        const QString c = KeyShortcut(*event).character();
        const bool shift = m & Qt::ShiftModifier;
        if (c == u"C" && !shift) copy(); else if (c == u"X" && !shift) cut(); else if (c == u"V" && !shift) paste(); else if (c == u"A" && !shift) selectAll();
        else if (e && ((c == u"Z" && shift) || (c == u"Y" && !shift))) e->redo(); else if (e && c == u"Z") e->undo();
        else if (event->key() == Qt::Key_Insert) copy();
        else { event->setAccepted(e && commands::run(KeyShortcut(*event), e)); return; }
        event->accept();
        return;
    }
    event->setAccepted(press(event->key(), m));
}
bool CanvasItem::press(int key, Qt::KeyboardModifiers m)
{
    if (!e) return false;
    const bool shift = m & Qt::ShiftModifier;
    const double step = shift ? 10 : 1;
    using T = SlideEditor::Tool;
    switch (key) {
    case Qt::Key_Left: case Qt::Key_Right: case Qt::Key_Up: case Qt::Key_Down: {
        if (m & (Qt::ControlModifier | Qt::AltModifier)) return false;
        const double x = key == Qt::Key_Left ? -step : key == Qt::Key_Right ? step : 0, y = key == Qt::Key_Up ? -step : key == Qt::Key_Down ? step : 0;
        if (!e->selectedCount()) { if (y != 0) e->step(y > 0 ? 1 : -1); return true; }
        e->applySelected(QStringLiteral("Move"), [&](ProElement &o) { auto f = o.frame(); f.x += x; f.y += y; o.setFrame(f); });
        e->commit();
        showNudge();
        return true;
    }
    case Qt::Key_PageUp: e->step(-1); return true;
    case Qt::Key_PageDown: e->step(1); return true;
    case Qt::Key_Insert: if (shift) paste(); return shift;
    case Qt::Key_Delete: if (shift) { cut(); return true; } [[fallthrough]];
    case Qt::Key_Backspace:
        if (e->tool() == T::Pen && !draft.isEmpty()) { draft.removeLast(); touch(); }
        else if (!deletePoint()) { e->remove(); e->commit(); }
        return true;
    case Qt::Key_Tab: e->selectNext(1); return true;
    case Qt::Key_Backtab: e->selectNext(-1); return true;
    case Qt::Key_Escape:
        if (isBusy()) stopDragging();
        else if (!draft.isEmpty()) { draft.clear(); touch(); }
        else if (e->tool() != T::Select) e->setTool(T::Select);
        else e->select({});
        return true;
    case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_F2:
        if (e->tool() == T::Pen && draft.size() > 1) finishPen(false);
        else if (e->tool() != T::Select) e->setTool(T::Select);
        else if (e->selectedCount() == 1) e->beginTyping(*e->selection().constBegin());
        return true;
    default: return false;
    }
}
void CanvasItem::choose(const QString &id) { commands::choose(id, e); }

// MARK: Files dropped on the canvas
void CanvasItem::dragEnterEvent(QDragEnterEvent *event) { event->setAccepted(e && e->hasSlide() && (event->mimeData()->hasUrls() || event->mimeData()->hasImage() || event->mimeData()->hasText() || event->mimeData()->hasFormat(QLatin1String(DragKind::mediaItem)))); }
void CanvasItem::dragMoveEvent(QDragMoveEvent *event) { event->acceptProposedAction(); }
void CanvasItem::dropEvent(QDropEvent *event) { if (drop(event->mimeData(), event->position())) { event->setDropAction(Qt::CopyAction); event->accept(); forceActiveFocus(); } else event->ignore(); }
bool CanvasItem::drop(const QMimeData *m, const QPointF &v)
{
    if (!e || !e->hasSlide()) return false;
    e->endTyping();
    if (const auto d = m->data(QLatin1String(DragKind::mediaItem)); !d.isEmpty()) {
        MediaItem i;
        if (json::read(QJsonDocument::fromJson(d).object(), i)) { e->insertFiles({i.path}, toSlide(v)); e->commit(); return true; }
    }
    e->paste(m, toSlide(v));
    e->commit();
    return true;
}

} // namespace amvon::editor
