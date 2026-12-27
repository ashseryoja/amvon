#include "Motion.h"
#include <algorithm>
#include <atomic>
#include <cmath>

namespace amvon {

double eased(double p)
{
    if (p <= 0) return 0;
    if (p >= 1) return 1;
    // A Bézier curve through (0.42, 0) and (0.58, 1): find the parameter for this x, then take its y.
    const auto x = [](double t) { return 3 * (1 - t) * (1 - t) * t * 0.42 + 3 * (1 - t) * t * t * 0.58 + t * t * t; };
    double low = 0, high = 1, t = p;
    for (int i = 0; i < 24; ++i) { (x(t) < p ? low : high) = t; t = (low + high) / 2; }
    return 3 * (1 - t) * t * t + t * t * t;
}

static quint64 nextNumber() { static std::atomic<quint64> n{0}; return ++n; }
Motion Motion::arriving(const Transition &t, double delay) { return {t, delay, false, false, nextNumber()}; }
Motion Motion::leaving(const Transition &t, double delay, bool keepsSolid) { return {t, delay, true, keepsSolid, nextNumber()}; }
bool Motion::fades() const { const auto k = transition.kind; return !keepsSolid && !isInstant(transition) && (k == Transition::Kind::Dissolve || k == Transition::Kind::FadeThroughBlack || k == Transition::Kind::Zoom); }

Pose Motion::at(double t, const QSizeF &size, const QSizeF &way) const
{
    using K = Transition::Kind;
    const double length = lengthOf(transition);
    Pose p;
    if (leaves && t >= total()) { p.opacity = 0; return p; }
    if (t < delay) { p.opacity = leaves ? 1 : 0; return p; }
    if (length <= 0 || (leaves && keepsSolid)) return p;
    const double part = std::clamp((t - delay) / length, 0.0, 1.0), e = eased(part), w = way.width(), h = way.height(), soft = size.width() * softness;
    const double go = leaves ? -e : 1 - e; // the way still to go, or gone already
    switch (transition.kind) {
    case K::Cut: break;
    case K::Dissolve: p.opacity = leaves ? 1 - e : e; break;
    case K::FadeThroughBlack: p.opacity = leaves ? 1 - eased(part * 2) : eased(part * 2 - 1); break;
    case K::SlideLeft: p.x = w * go; break;
    case K::SlideRight: p.x = -w * go; break;
    case K::SlideUp: p.y = h * go; break;
    case K::SlideDown: p.y = -h * go; break;
    case K::Zoom: p.opacity = leaves ? 1 - e : e; p.scale = leaves ? 1 + 0.2 * e : 0.8 + 0.2 * e; break;
    case K::Wipe: {
        // The edge runs from left to right: solid behind it for what arrives, before it for what leaves.
        const double edge = (size.width() + soft) * e;
        if (soft > 0) p.ramp = leaves ? Ramp{(soft - edge) / soft, 1 / soft} : Ramp{edge / soft, -1 / soft};
        break;
    }
    }
    return p;
}

void Move::take(const std::optional<Motion> &a, const std::optional<Motion> &l)
{
    if ((a ? a->number : 0) != (in ? in->number : 0)) inBegin = -1;
    if ((l ? l->number : 0) != (out ? out->number : 0)) outBegin = -1;
    in = a; out = l;
}
Move::State Move::at(double now, const QSizeF &size, const QSizeF &way)
{
    State s;
    s.rect = QRectF({0, 0}, size);
    const double w = size.width();
    // From its own x to the place on screen: x × scale + shift.
    double scale = 1, shift = 0;
    const auto apply = [&](const Motion &m, double &begin, Ramp &ramp) {
        if (begin < 0) begin = now;
        const double t = now - begin;
        const auto p = m.at(t, size, way);
        if (t < m.total()) s.isMoving = true;
        s.opacity *= p.opacity;
        // An edge counts in the place where the layer lies before this motion moves it.
        if (p.ramp) ramp = {p.ramp->a + p.ramp->b * shift, p.ramp->b * scale};
        const QPointF middle(w / 2, size.height() / 2);
        s.rect = QRectF(middle + (s.rect.topLeft() - middle) * p.scale + QPointF(p.x, p.y), s.rect.size() * p.scale);
        scale *= p.scale; shift = s.rect.left();
    };
    if (in) apply(*in, inBegin, s.ramps[0]);
    if (out) apply(*out, outBegin, s.ramps[1]);
    return s;
}

TickerMotion::TickerMotion(const ProScroller &s, double box, double text, double speed)
{
    const double v = qMax(speed, 1.0);
    start = s.startsOffScreen ? box : 0;
    if (s.repeats) {
        period = qMax(text + qMax(0.0, s.gap) * box, 1.0); firstDuration = start / v; loopDuration = period / v;
        copies = int(std::ceil(box / period)) + 1;
    } else {
        firstEnd = s.startsOffScreen ? -text : qMin(0.0, box - text);
        firstDuration = (start - firstEnd) / v;
    }
}
double TickerMotion::offset(double t) const
{
    if (t < firstDuration) return start + (firstEnd - start) * qMax(0.0, t) / firstDuration;
    return loopDuration > 0 ? -period * std::fmod((t - firstDuration) / loopDuration, 1.0) : firstEnd;
}

} // namespace amvon
