#pragma once
#include <algorithm>
#include <optional>

/// What the strip of a timeline shows when it is zoomed and while it plays, in points.
namespace amvon::strip {

/// Points for one second when it is shown largest.
inline constexpr double largest = 400;
/// Points for one second after a zoom, or zero when everything fits: then the strip goes on fitting.
inline double zoomed(double points, double by, double fitting) { const double n = points * by; return n <= fitting ? 0 : std::min(largest, n); }
/// Where the strip begins so that what is in its middle stays there. `from`, `width`: what is seen now.
inline double keepingMiddle(double from, double width, double old, double now) { return std::max(0.0, (from + width / 2) * now / old - width / 2); }
/// Where the strip has to begin to show the playhead at `x`, or nothing when it can stay. It turns the page when the head runs out of it, but stays where somebody has scrolled away to. `was`: where the head came from, nothing when it was put there and should be seen.
inline std::optional<double> following(double x, std::optional<double> was, double from, double width)
{
    const auto seen = [&](double at) { return at >= from && at <= from + width; };
    if (seen(x) || (was && !seen(*was))) return std::nullopt;
    return std::max(0.0, x - width * 0.1);
}

} // namespace amvon::strip
