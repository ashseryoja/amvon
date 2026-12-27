#pragma once
#include "OutputPlan.h"
#include <QRect>
#include <QTransform>
#include <array>

// Where a picture lands and how it is corrected, as plain numbers.
namespace amvon::geometry {

/// The perspective that moves the corners of a `size` rectangle by `offsets` (top left, top right, bottom right, bottom left, as fractions; right and down are positive).
QTransform cornerPin(const QList<ProSize> &offsets, const QSizeF &size);
/// The largest rectangle of the given shape inside `size`, centred. A rounding difference of a pixel is not worth a black line at the edge.
QRectF fit(double aspect, const QSizeF &size);
/// The pixels of a display that an output fills, inside `display`.
QRect pixels(const OutputTarget &t, const QRect &display);
/// Keeps the shape of a plain window while it is dragged by an edge. `frame`: what the system draws around the picture. `width` or `height`: the edge that leads.
QRect shaped(const QRect &window, const QMargins &frame, double aspect, bool widthLeads, bool keepsRight, bool keepsBottom, const QSize &least);

/// What is done to the finished picture of one output. The values are light, the way a projector's brightness adds up, not pixel values.
struct Correction {
    /// White where there is a picture, black where there is none; nothing else counts then.
    bool isKey = false;
    double power = 1;
    std::array<double, 3> gain{1, 1, 1};
    double lift = 0;
    /// Parts of the width that overlap the neighbours: darkened so that two projectors together are as bright as one.
    double left = 0, right = 0;
    Correction() = default;
    Correction(const OutputTarget &t, const OutputPlan::Blend &b);
    bool changesColour() const { return isKey || power != 1 || gain != std::array<double, 3>{1, 1, 1} || lift != 0; }
    bool isNothing() const { return !changesColour() && left <= 0 && right <= 0; }
    bool operator==(const Correction &) const = default;
};

/// Pictures passed round in a ring: each frame goes into the place of the oldest one, which has just been shown.
struct DelayLine {
    int delay = 0;
    qint64 count = 0;
    explicit DelayLine(int d = 0) : delay(qBound(0, d, 60)) {}
    int places() const { return delay + 1; }
    struct Step { int write = 0; std::optional<int> show; };
    /// Where the new frame goes, and the place of the one from `delay` frames ago once there is one.
    Step next() { const int n = places(); Step s{int(count % n), {}}; ++count; if (count >= n) s.show = int(count % n); return s; }
};

} // namespace amvon::geometry
