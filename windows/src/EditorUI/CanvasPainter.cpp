#include "CanvasPainter.h"
#include "Core/Words.h"
#include "Design/Fonts.h"
#include <QPainter>
#include <cmath>

namespace amvon::editor {

// MARK: Helpers
void CanvasPainter::edge()
{
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(view.color("line2"), 1));
    p->drawRect(view.slideRect().adjusted(-0.5, -0.5, 0.5, 0.5));
}
void CanvasPainter::grid()
{
    const QRectF seen = view.slideRect().intersected(view.boundingRect());
    double step = options.gridStep();
    while (step * view.scale() < 6) step *= 2;
    const QPointF a = view.toSlide(seen.topLeft()), b = view.toSlide(seen.bottomRight());
    QList<QLineF> lines;
    for (double i = std::ceil(a.x() / step); i <= b.x() / step; ++i) { const double x = std::round(view.toView({i * step, 0}).x()) + 0.5; lines.append(QLineF(x, seen.top(), x, seen.bottom())); }
    for (double i = std::ceil(a.y() / step); i <= b.y() / step; ++i) { const double y = std::round(view.toView({0, i * step}).y()) + 0.5; lines.append(QLineF(seen.left(), y, seen.right(), y)); }
    p->setPen(QPen(view.color("line2"), 1));
    p->drawLines(lines);
}
void CanvasPainter::safeArea()
{
    const QRectF r = view.slideRect();
    for (const double part : {0.05, 0.1}) {
        // What old televisions and projectors cut off: action within 90 %, words within 80 %.
        QPainterPath m;
        m.addRect(QRectF(std::round(r.x() + r.width() * part) + 0.5, std::round(r.y() + r.height() * part) + 0.5, std::round(r.width() * (1 - 2 * part)), std::round(r.height() * (1 - 2 * part))));
        p->save(); p->setOpacity(0.6); outline(p, m, view.color("ink"), part > 0.06); p->restore();
    }
}
void CanvasPainter::guideLines(const QList<ProGuide> &list)
{
    for (const auto &g : list) {
        const QPointF v = view.toView({g.position, g.position});
        QPainterPath m;
        if (g.isVertical) { m.moveTo(std::round(v.x()) + 0.5, 0); m.lineTo(std::round(v.x()) + 0.5, view.height()); }
        else { m.moveTo(0, std::round(v.y()) + 0.5); m.lineTo(view.width(), std::round(v.y()) + 0.5); }
        p->save(); p->setOpacity(0.6); outline(p, m, view.color("ink"), true); p->restore();
    }
}
static QFont smallFont(int size, QFont::Weight weight = QFont::Medium)
{
    QFont f(Fonts::text());
    f.setPixelSize(size); f.setWeight(weight);
    f.setFeature("tnum", 1);
    return f;
}
void CanvasPainter::rulers(const QList<ProGuide> &list)
{
    const double w = options.ruler();
    p->fillRect(QRectF(0, 0, view.width(), w), view.color("panel")); p->fillRect(QRectF(0, 0, w, view.height()), view.color("panel"));
    p->fillRect(QRectF(w, w - 1, view.width(), 1), view.color("line")); p->fillRect(QRectF(w - 1, w, 1, view.height()), view.color("line"));
    double step = 5000;
    for (const double s : {10., 20., 50., 100., 200., 500., 1000., 2000.}) if (s * view.scale() >= 52) { step = s; break; }
    const double minor = step / 5;
    const QFont f = smallFont(9, QFont::Normal);
    const QFontMetricsF m(f);
    p->setFont(f);
    const auto ticks = [&](bool vertical) {
        const double from = vertical ? view.toSlide({0, w}).y() : view.toSlide({w, 0}).x(), to = vertical ? view.toSlide({0, view.height()}).y() : view.toSlide({view.width(), 0}).x();
        for (double i = std::ceil(from / minor); i <= to / minor; ++i) {
            const double v = i * minor, at = vertical ? view.toView({0, v}).y() : view.toView({v, 0}).x();
            const bool big = int(i) % 5 == 0;
            const double len = big ? 6 : 3;
            p->fillRect(vertical ? QRectF(w - len - 1, at, len, 1) : QRectF(at, w - len - 1, 1, len), view.color(big ? "ink4" : "line2"));
            if (!big) continue;
            const QString t = QString::number(qRound(v));
            p->setPen(view.color("ink3"));
            if (vertical) { p->save(); p->translate(1, at + 3 + m.horizontalAdvance(t)); p->rotate(-90); p->drawText(QPointF(0, m.ascent()), t); p->restore(); }
            else p->drawText(QPointF(at + 3, 1 + m.ascent()), t);
        }
    };
    p->save(); p->setClipRect(QRectF(w, 0, view.width() - w, w)); ticks(false); p->restore();
    p->save(); p->setClipRect(QRectF(0, w, w, view.height() - w)); ticks(true); p->restore();
    p->fillRect(QRectF(0, 0, w, w), view.color("panel"));
    for (const auto &g : list) {
        const QPointF v = view.toView({g.position, g.position}), at = g.isVertical ? QPointF(v.x(), w - 5) : QPointF(w - 5, v.y());
        if ((g.isVertical ? at.x() : at.y()) > w) knob(at, true, true, 7);
    }
}

// MARK: Objects
void CanvasPainter::objects(const SlideEditor &e, const Grips &grips)
{
    const QFont f = smallFont(10);
    const QFontMetricsF m(f);
    p->setFont(f);
    auto *typing = e.typing();
    for (const auto &one : e.elements()) {
        if (one.isHidden()) continue;
        const QRectF v = view.placement().mapRect(boundsOf(one));
        // Names the live source over an object whose words come from somewhere else.
        if (const auto l = links::kind(one); l && !(typing && typing->id == one.id())) {
            const QString t = links::title(*l);
            const QRectF r(v.left(), v.top(), qMin(m.horizontalAdvance(t) + 10, qMax(v.width(), 30.0)), m.height() + 4);
            p->fillRect(r, QColor::fromRgbF(0, 0, 0, 0.75f));
            p->setPen(view.color("ink"));
            p->drawText(r.adjusted(5, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, t);
        }
        if (TextLayout::overflows(one)) {
            const QString t = QStringLiteral("Text is cut off");
            const double w = m.horizontalAdvance(t) + 10, h = m.height() + 4;
            const QRectF r(qMax(v.left(), v.right() - w), v.bottom() - h, w, h);
            p->fillRect(r, QColor::fromRgbF(0, 0, 0, 0.8f));
            p->setPen(view.color("warn"));
            p->drawText(r, Qt::AlignCenter, t);
        }
    }
    const auto around = [&](const ProElement &one, bool dashed) { QPainterPath r; r.addRect(rectOf(one)); outline(p, (placed(one) * view.placement()).map(r), view.color("ink"), dashed); };
    if (typing) { if (const auto *one = e.element(typing->id)) around(*one, true); return; }
    for (const auto &one : e.selected()) around(one, one.isLocked() || one.isHidden());
    if (e.tool() == SlideEditor::Tool::Points) return;
    for (const auto &[h, at] : grips.handles()) knob(at);
    if (const auto at = grips.knob()) knob(*at, true);
}
void CanvasPainter::alignment(const Alignment &lines)
{
    const QRectF slide = view.slideRect().adjusted(-14, -14, 14, 14), all = view.boundingRect();
    const QSizeF size = view.slideSize();
    const auto line = [&](bool vertical, double at, const QRectF &from, bool dashed) {
        const double v = std::round(vertical ? view.toView({at, 0}).x() : view.toView({0, at}).y()) + 0.5;
        const QLineF l = vertical ? QLineF(v, from.top(), v, from.bottom()) : QLineF(from.left(), v, from.right(), v);
        // A dark edge keeps it apart from light pictures.
        for (const bool under : {true, false}) {
            QColor c = under ? QColor(Qt::black) : view.color("guide");
            c.setAlphaF(under ? dashed ? 0.25f : 0.4f : dashed ? 0.55f : 1.f);
            QPen pen(c, under ? 3 : 1);
            pen.setCapStyle(Qt::FlatCap);
            if (dashed) pen.setDashPattern(under ? QList<qreal>{4.0 / 3, 4.0 / 3} : QList<qreal>{4, 4});
            p->setPen(pen);
            p->drawLine(l);
        }
    };
    line(true, size.width() / 2, slide, true); line(false, size.height() / 2, slide, true);
    for (const double x : lines.x) line(true, x, all, false);
    for (const double y : lines.y) line(false, y, all, false);
}
void CanvasPainter::marquee(const QRectF &r)
{
    const QRectF v = view.placement().mapRect(r);
    p->fillRect(v, view.color("hover"));
    QPainterPath m;
    m.addRect(v);
    outline(p, m, view.color("ink"));
}

// MARK: Outlines
void CanvasPainter::pen(const QList<ProPathPoint> &draft, std::optional<QPointF> next)
{
    if (draft.isEmpty()) return;
    auto pts = draft;
    if (next) { const auto at = view.toSlide(*next); pts.append(corner(at.x(), at.y())); }
    outline(p, view.placement().map(SlideRenderer::path(pts, false, QRectF(0, 0, 1, 1))), view.color("ink"), false, 1.5);
    for (qsizetype i = 0; i < draft.size(); ++i) knob(view.toView({draft[i].x, draft[i].y}), true, i == 0, 7);
}
void CanvasPainter::sketch(const QList<QPointF> &points)
{
    if (points.size() < 2) return;
    QPainterPath m(view.toView(points.first()));
    for (const auto &q : points) m.lineTo(view.toView(q));
    outline(p, m, view.color("ink"), false, 1.5);
}
void CanvasPainter::points(const ProElement &e, std::optional<int> inUse)
{
    const QColor ink = view.color("ink");
    outline(p, (placed(e) * view.placement()).map(SlideRenderer::path(e, rectOf(e))), ink);
    const auto pts = e.path();
    for (qsizetype i = 0; i < pts.size(); ++i) {
        const auto &q = pts[i];
        const QPointF at = view.toView(onSlide(e, q.x, q.y));
        const bool active = inUse == int(i);
        if (active) for (const QPointF &h : {QPointF(q.inX, q.inY), QPointF(q.outX, q.outY)}) if (h.x() != q.x || h.y() != q.y) {
            const QPointF v = view.toView(onSlide(e, h.x(), h.y()));
            QPainterPath m(at);
            m.lineTo(v);
            outline(p, m, ink);
            knob(v, true, false, 7);
        }
        knob(at, q.isCurved(), active, 8);
    }
}

// MARK: Pieces
void CanvasPainter::knob(const QPointF &at, bool round, bool filled, double size)
{
    const QRectF r(at.x() - size / 2, at.y() - size / 2, size, size);
    p->setBrush(filled ? view.color("ink") : QColor(Qt::black));
    p->setPen(QPen(filled ? QColor::fromRgbF(0, 0, 0, 0.6f) : view.color("ink"), 1));
    if (round) p->drawEllipse(r); else p->drawRoundedRect(r, 2, 2);
}
void CanvasPainter::chip(const QString &words, const QPointF &at)
{
    const QFont f = smallFont(11);
    const QFontMetricsF m(f);
    QRectF r(at.x() + 14, at.y() + 16, m.horizontalAdvance(words) + 16, m.height() + 8);
    r.moveLeft(qMin(r.left(), view.width() - r.width() - 4)); r.moveTop(qMin(r.top(), view.height() - r.height() - 4));
    p->setPen(QPen(view.color("line2"), 1));
    p->setBrush(QColor::fromRgbF(0, 0, 0, 0.85f));
    p->drawRoundedRect(r, r.height() / 2, r.height() / 2);
    p->setPen(view.color("ink")); p->setFont(f);
    p->drawText(r, Qt::AlignCenter, words);
}

} // namespace amvon::editor
