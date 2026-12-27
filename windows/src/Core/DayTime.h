#pragma once
#include <QDateTime>
#include <QTimeZone>
#include <chrono>
#include <cmath>

// Times of day that stay right on the days when clocks are set forward or back, and time as live tools count it.

namespace amvon {

/// Seconds that only ever grow, also while the computer sleeps, whatever happens to the clock on the wall.
inline double steadySeconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
/// Seconds since 1970, with their fraction.
inline double wallSeconds() { return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(); }

/// The moment a clock in this zone shows this time on this day. A time that is skipped that day becomes the first one after the gap; of a time that comes twice the first is meant.
inline QDateTime momentOf(const QDate &day, int secondsFromMidnight, const QTimeZone &zone)
{
    const QTime time = QTime(0, 0).addSecs(((secondsFromMidnight % 86400) + 86400) % 86400);
    const QDateTime d(day, time, zone, QDateTime::TransitionResolution::RelativeToBefore);
    if (d.time() == time) return d;
    const auto gap = zone.previousTransition(d.addSecs(1));
    return gap.atUtc.isValid() && qAbs(gap.atUtc.secsTo(d)) < 6 * 3600 ? gap.atUtc.toTimeZone(zone) : d;
}
/// The next moment with this time of day, `from` included.
inline double nextTimeOfDay(int secondsFromMidnight, double from, const QTimeZone &zone)
{
    const QDate today = QDateTime::fromMSecsSinceEpoch(qint64(std::floor(from * 1000)), zone).date();
    for (int i = -1; i < 3; ++i) if (const double t = double(momentOf(today.addDays(i), secondsFromMidnight, zone).toMSecsSinceEpoch()) / 1000; t >= from - 0.001) return t;
    return from;
}
/// The last moment with this time of day before `from`.
inline double lastTimeOfDay(int secondsFromMidnight, double from, const QTimeZone &zone)
{
    const QDate today = QDateTime::fromMSecsSinceEpoch(qint64(std::floor(from * 1000)), zone).date();
    for (int i = 1; i > -3; --i) if (const double t = double(momentOf(today.addDays(i), secondsFromMidnight, zone).toMSecsSinceEpoch()) / 1000; t < from) return t;
    return from;
}

} // namespace amvon
