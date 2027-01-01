#include "Canvas.h"
#include "CanvasPainter.h"
#include "Core/Words.h"
#include <QCursor>
#include <QJsonDocument>
#include <QMimeData>
#include <QNativeGestureEvent>
#include <cmath>

namespace amvon::editor {

CanvasItem::CanvasItem(QQuickItem *parent, CanvasOptions *options) : SlideSurface(parent), options(options ? options : CanvasOptions::shared())
{
    setFlag(ItemAcceptsDrops);
    connect(this, &SlideSurface::editorChanged, this, [this] {
        if (!e) return;
        connect(e, &SlideEditor::zoomRequested, this, [this](double to) { zoom(to); });
        e->setZoom(k);
    });
    connect(this->options, &CanvasOptions::changed, this, [this] { refresh(); });
}
void CanvasItem::refreshed()
{
    if (!e) return;
    outlines.follow();
    if (e->tool() == SlideEditor::Tool::Points && !e->element(e->pointsOf())) QMetaObject::invokeMethod(e, [ed = e] { if (ed) ed->setTool(SlideEditor::Tool::Select); }, Qt::QueuedConnection);
    showCursor();
}

// MARK: Place and zoom
void CanvasItem::layoutSlide()
{
    if (!isFitted || width() <= 40 || height() <= 40) return;
    const double pad = 28, r = options->ruler();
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
void CanvasItem::pan(const QPointF &to) { isFitted = false; corner = to; keepInSight(); refresh(); }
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
    pan(corner + (event->modifiers() & Qt::ShiftModifier && d.x() == 0 ? QPointF(d.y(), 0) : d));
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
void CanvasItem::paintOver(QPainter *p)
{
    CanvasPainter draw(p, *this, *options);
    const bool hasSlide = e && e->hasSlide();
    const auto guideLines = hasSlide && options->showsGuides() ? guides(e->slide()) : QList<ProGuide>();
    draw.edge();
    if (hasSlide) {
        using T = SlideEditor::Tool;
        paintWords(p);
        if (options->showsGrid()) draw.grid();
        if (options->showsSafeArea()) draw.safeArea();
        draw.guideLines(guideLines);
        draw.objects(*e, grips);
        if (hand.isPlacing() || nudged.isActive()) draw.alignment(lines);
        if (const auto r = hand.marquee()) draw.marquee(*r);
        draw.pen(outlines.draft(), !isBusy() && e->tool() == T::Pen ? std::optional(pointer) : std::nullopt);
        draw.sketch(hand.sketch());
        if (const auto *one = e->tool() == T::Points ? e->element(e->pointsOf()) : nullptr) draw.points(*one, outlines.pointInUse());
    }
    if (options->showsRulers()) draw.rulers(guideLines);
    if (const QString t = hand.readout(); !t.isEmpty()) draw.chip(t, pointer);
}
void CanvasItem::showNudge()
{
    const auto list = grips.movable();
    if (list.isEmpty()) return;
    lines.meet(list);
    nudged.start(900, this);
    touch();
}
void CanvasItem::timerEvent(QTimerEvent *event)
{
    if (event->timerId() != nudged.timerId()) { SlideSurface::timerEvent(event); return; }
    nudged.stop();
    touch();
}

// MARK: Mouse
void CanvasItem::down(const QPointF &v, int clicks, Qt::KeyboardModifiers m)
{
    if (!e || !e->hasSlide()) return;
    pointer = v;
    panning.reset();
    const bool isOnSlide = !options->isOnRuler(v);
    if (isOnSlide && e->typing()) { if (typingPress(v, clicks, m)) return; e->endTyping(); }
    hand.down(v, clicks, m);
    // Typing began: the caret stands where the click was, and dragging on selects from there.
    if (isOnSlide && e->typing() && !typingPress(v, 1, {})) { const int at = positionAt(v); e->typing()->select(at, at); }
    touch();
}
void CanvasItem::moved(const QPointF &v, Qt::KeyboardModifiers m)
{
    pointer = v;
    if (panning) { pan(panning->was + (v - panning->at)); return; }
    if (!hand.isBusy()) return;
    hand.moved(v, m);
    touch();
}
void CanvasItem::up(const QPointF &v) { hand.up(v); touch(); }
void CanvasItem::stopDragging() { panning.reset(); hand.stop(); touch(); }
void CanvasItem::mousePressEvent(QMouseEvent *event)
{
    event->accept();
    // What is being dragged goes on.
    if (event->button() == Qt::MiddleButton && isBusy()) return;
    // A number still being typed beside the canvas goes to the objects it was meant for, as a step of its own.
    forceActiveFocus(Qt::MouseFocusReason);
    if (e) e->flush();
    const QPointF v = event->position();
    if (event->button() == Qt::MiddleButton) { panning = Pan{v, corner}; setCursor(Qt::ClosedHandCursor); return; }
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
        const auto below = grips.under(v);
        if (const auto h = grips.hit(v)) { if (!e->selection().contains(h->id())) e->select({h->id()}); } else e->select({});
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
    if (panning) { panning.reset(); showCursor(); refresh(); return; }
    if (event->button() == Qt::LeftButton) up(event->position());
    showCursor();
}
void CanvasItem::mouseUngrabEvent() { SlideSurface::mouseUngrabEvent(); if (isBusy()) stopDragging(); }
void CanvasItem::hoverMoveEvent(QHoverEvent *event)
{
    pointer = event->position();
    if (e && e->tool() == SlideEditor::Tool::Pen && !outlines.draft().isEmpty()) touch();
    showCursor();
}
void CanvasItem::showCursor()
{
    if (!e || !window()) return;
    const auto shape = [&]() -> Qt::CursorShape {
        if (options->isOnRuler(pointer)) return pointer.x() < options->ruler() ? Qt::SizeHorCursor : Qt::SizeVerCursor;
        if (e->tool() == SlideEditor::Tool::Pen || e->tool() == SlideEditor::Tool::Freehand) return Qt::CrossCursor;
        if (e->typing() && covers(e->typing()->element(), toSlide(pointer), 0)) return Qt::IBeamCursor;
        if (grips.isOnKnob(pointer)) return Qt::PointingHandCursor;
        if (const auto h = grips.handleAt(pointer)) return grips.cursor(*h);
        return Qt::ArrowCursor;
    }();
    if (cursor().shape() != shape) setCursor(shape);
}

// MARK: Keys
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
        if (e->tool() == T::Pen && !outlines.draft().isEmpty()) { outlines.takeBackPoint(); touch(); }
        else if (!outlines.remove()) { e->remove(); e->commit(); }
        return true;
    case Qt::Key_Tab: e->selectNext(1); return true;
    case Qt::Key_Backtab: e->selectNext(-1); return true;
    case Qt::Key_Escape:
        if (isBusy()) stopDragging();
        else if (!outlines.draft().isEmpty()) { outlines.giveUp(); touch(); }
        else if (e->tool() != T::Select) e->setTool(T::Select);
        else e->select({});
        return true;
    case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_F2:
        if (e->tool() == T::Pen && outlines.draft().size() > 1) outlines.finish(false);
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
