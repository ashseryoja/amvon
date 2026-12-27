#pragma once
#include "Core/DayTime.h"
#include "Core/Models.h"

namespace amvon {

/// Time as the live tools see it. Tests supply their own.
class LiveClock {
public:
    virtual ~LiveClock() = default;
    /// The clock on the wall, for times of day: seconds since 1970.
    virtual double now() const { return wallSeconds(); }
    /// Seconds that only ever grow, also while the computer sleeps.
    virtual double uptime() const { return steadySeconds(); }
    virtual QTimeZone zone() const { return QTimeZone::systemTimeZone(); }
};

enum class TimerFormat { Automatic, Hours, Minutes, Seconds, HoursMinutes, Tenths };
/// "5:00, hours when needed"
QString title(TimerFormat f);

inline constexpr ProColor timerWarning{1, 0.80, 0.25}, timerOverrun{1, 0.52, 0.18};
/// How a timer looks: kept beside `TimerSpec`, which only says what it counts.
struct TimerStyle {
    struct Warning {
        double seconds = 0;
        ProColor color = ProColor::white();
        template<class V, class S> static void fields(V &v, S &s) { v("seconds", s.seconds); v("color", s.color); }
        bool operator==(const Warning &) const = default;
    };
    TimerFormat format = TimerFormat::Automatic;
    /// The colour applies when this much time or less is left. The smallest matching one wins.
    QList<Warning> warnings{{60, timerWarning}};
    std::optional<ProColor> overrunColor = timerOverrun;
    QJsonValue toJson() const;
    bool fromJson(const QJsonValue &j);
    bool operator==(const TimerStyle &) const = default;
};

/// One timer in motion. Holds moments, never a running count, so it cannot drift.
struct TimerRun {
    enum class Phase { Idle, Running, Paused, Finished };
    Phase phase = Phase::Idle;
    /// Time counted before the current stretch, and the uptime at which that stretch began.
    double banked = 0;
    std::optional<double> since;
    /// The moment a time-of-day timer counts to.
    std::optional<double> target;
    /// Seconds the operator added or took away.
    double shift = 0;
    /// What a stopped time-of-day timer shows.
    std::optional<double> held;
    bool operator==(const TimerRun &) const = default;
};

namespace timing {
/// A time of day that passed no longer ago than this counts as overrun, not as tomorrow.
inline constexpr double overrunWindow = 3 * 3600;
/// Seconds on the timer: left for countdowns, passed for elapsed ones. Nothing when a time-of-day timer is not started.
std::optional<double> value(const TimerSpec &s, const TimerRun &r, double now, double uptime);
/// Seconds until the end, or nothing when there is no end.
std::optional<double> remaining(const TimerSpec &s, double value);
inline bool countsDown(const TimerSpec &s) { return s.kind.type != TimerSpec::Kind::Type::Elapsed; }
inline bool hasEnd(const TimerSpec &s) { return countsDown(s) || s.kind.to; }
/// Next moment with this time of day, right on days with a clock change too.
double target(double secondsFromMidnight, double now, bool allowsOverrun, const QTimeZone &zone);
/// The seconds behind the text, rounded the same way: countdowns round up, so 5:00 stays for the first second and 0:00 appears exactly at the end.
double rounded(double v, bool tenths, bool countsDown);
QString text(double v, TimerFormat f, bool countsDown);
std::optional<ProColor> color(std::optional<double> remaining, const TimerStyle &style);
/// Seconds until the text or colour changes next, so the engine can sleep in between.
double untilChange(double v, std::optional<double> remaining, const TimerStyle &style, bool countsDown);
/// "Countdown from 5:00", "Until 10:00", "Counts up from 1:00 to 2:00"
QString summary(const TimerSpec &s);
}

/// Lengths as people type them: "5", "5:00", "1:30:00", "90s", "5m", "1h 30m".
namespace lengths {
std::optional<double> parse(const QString &s);
QString text(double seconds);
}
/// "10:00", "10:00:30", "7:30 pm", "19".
namespace timeOfDay {
std::optional<double> parse(const QString &s);
QString text(double seconds);
}

} // namespace amvon

AMVON_NAMES(amvon::TimerFormat, {TimerFormat::Automatic, "automatic"}, {TimerFormat::Hours, "hours"}, {TimerFormat::Minutes, "minutes"}, {TimerFormat::Seconds, "seconds"}, {TimerFormat::HoursMinutes, "hoursMinutes"}, {TimerFormat::Tenths, "tenths"})
