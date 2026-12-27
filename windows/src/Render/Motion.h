#pragma once
#include "ElementStyle.h"
#include <QMatrix4x4>
#include <QSizeF>
#include <optional>

// How things on air move, as plain arithmetic: where they are a number of seconds after they set off. The scene graph asks for every frame, tests ask for any moment.

namespace amvon {

inline double lengthOf(const Transition &t) { return t.kind == Transition::Kind::Cut ? 0 : qMax(0.0, t.duration); }
inline bool isInstant(const Transition &t) { return lengthOf(t) <= 0; }

/// Slow, fast, slow: the usual curve of the Mac, so both programs move alike.
double eased(double p);

/// A soft edge: how much of a point is seen, `a + b × x`, cut to 0…1.
struct Ramp {
    double a = 1, b = 0;
    bool isNothing() const { return a >= 1 && b == 0; }
    bool operator==(const Ramp &) const = default;
};
/// The state of something that moves. It scales about its middle first and is shifted after that; the ramp counts in its own units from its left edge.
struct Pose {
    double opacity = 1, x = 0, y = 0, scale = 1;
    std::optional<Ramp> ramp;
    bool isStill() const { return opacity == 1 && x == 0 && y == 0 && scale == 1 && !ramp; }
};
/// One arrival or departure.
struct Motion {
    /// Width of the soft edge of a wipe, as a part of the width.
    static constexpr double softness = 0.06;
    Transition transition;
    double delay = 0;
    bool leaves = false;
    /// Stays solid underneath whatever covers it, and is gone at the end. Two pictures that change places never dip to black that way.
    bool keepsSolid = false;
    /// Tells one motion from the next, so that each starts once.
    quint64 number = 0;
    static Motion arriving(const Transition &t, double delay = 0);
    static Motion leaving(const Transition &t, double delay = 0, bool keepsSolid = false);
    double total() const { return delay + lengthOf(transition); }
    /// `size`: its own. `way`: how far a push goes, the size of what it moves through.
    Pose at(double seconds, const QSizeF &size, const QSizeF &way) const;
    bool fades() const;
    bool wipes() const { return transition.kind == Transition::Kind::Wipe && !keepsSolid; }
};
/// Something arriving and leaving at once: a transition that is cut short carries on from exactly where it was instead of jumping.
struct Move {
    std::optional<Motion> in, out;
    double inBegin = -1, outBegin = -1;
    /// Takes over new motions and keeps the clock of those it knows.
    void take(const std::optional<Motion> &arriving, const std::optional<Motion> &leaving);
    struct State {
        double opacity = 1;
        QRectF rect;           ///< where it is, when `size` lies at the origin
        Ramp ramps[2];         ///< in its own units
        bool isMoving = false;
    };
    /// A motion sets off with the first frame that shows it.
    State at(double now, const QSizeF &size, const QSizeF &way);
};

/// Where scrolling text is over time: a first pass, then an endless loop. Offsets run along the reading direction, starting at the edge of the box.
struct TickerMotion {
    double start = 0, firstEnd = 0, firstDuration = 0, period = 0, loopDuration = 0;
    int copies = 1;
    TickerMotion() = default;
    /// `box` and `text` are lengths along the direction of movement; `speed` is in the same units per second.
    TickerMotion(const ProScroller &s, double box, double text, double speed);
    double offset(double t) const;
    bool isMoving(double t) const { return loopDuration > 0 || t < firstDuration; }
};
inline bool isHorizontal(const ProScroller &s) { return s.direction == ProScroller::Direction::Left || s.direction == ProScroller::Direction::Right; }

} // namespace amvon
