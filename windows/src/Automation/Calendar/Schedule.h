#pragma once
#include "Automation/WallTime.h"
#include "Core/Models.h"
#include "Core/Store.h"
#include <QHash>
#include <QSet>
#include <QTimer>
#include <functional>
#include <set>

namespace amvon {

struct ScheduledEvent {
    struct When {
        bool isWeekly = false;
        WallTime once;
        /// 1 = Sunday … 7 = Saturday. The time is on the clock, not an interval, so it stays right when clocks change.
        std::set<int> days;
        int hour = 0, minute = 0, second = 0;
        static When at(WallTime t) { When w; w.once = t; return w; }
        static When weekly(const std::set<int> &days, int hour, int minute, int second = 0) { When w; w.isWeekly = true; w.days = days; w.hour = hour; w.minute = minute; w.second = second; return w; }
        int seconds() const { return hour * 3600 + minute * 60 + second; }
        QJsonValue toJson() const;
        bool fromJson(const QJsonValue &j);
        bool operator==(const When &) const = default;
    };
    QUuid id = QUuid::createUuid();
    QString name;
    bool isOn = true;
    When when;
    std::optional<Command> command;
    std::optional<WallTime> lastRun;
    /// Times before this are not made up for: the event did not exist yet or was off. `Scheduler` keeps it, whoever changes the event.
    WallTime since = WallTime::now();

    std::optional<double> next(double after, const QTimeZone &zone) const;
    /// The latest time in the half-open range `(from, to]`.
    std::optional<double> latest(double from, double to, const QTimeZone &zone) const;
    /// When this should have run and did not, if that was not too long ago. However many times were missed, the answer is one.
    std::optional<double> due(double now, double limit, const QTimeZone &zone) const;
    template<class V, class S> static void fields(V &v, S &s) { v("id", s.id); v("name", s.name); v("isOn", s.isOn); v("when", s.when); v("command", s.command); v("lastRun", s.lastRun); v("since", s.since); }
    bool operator==(const ScheduledEvent &) const = default;
};
/// 1 = Sunday … 7 = Saturday, as in the files.
inline int weekday(const QDate &d) { return d.dayOfWeek() % 7 + 1; }

/// Runs scheduled commands and wakes up again after sleep, clock and time zone changes.
class Scheduler : public QObject {
    Q_OBJECT
public:
    struct Entry { double time; QString text; bool ok; };
    struct Coming { ScheduledEvent event; double time; };
    Scheduler(Workspace &ws, double limit, QObject *parent = nullptr);
    Store<ScheduledEvent> store;
    std::function<bool(const Command &)> run = [](const Command &) { return false; };
    std::function<QString(const Command &)> title = [](const Command &) { return QString(); };
    /// Replaced in tests.
    std::function<double()> now = &wallSeconds;
    std::function<QTimeZone()> zone = [] { return QTimeZone::systemTimeZone(); };

    /// How late an event may still run, in seconds.
    double limit() const { return late; }
    void setLimit(double v);
    const QList<Entry> &log() const { return done; }
    std::optional<double> next() const { return coming; }
    void check();
    /// The next few runs of everything that is on.
    QList<Coming> upcoming(int n, double after) const;
signals:
    void changed();
    void limitChanged();
private:
    void settle(double now);
    QTimer timer;
    double late;
    QList<Entry> done;
    std::optional<double> coming;
    bool checking = false;
    /// Every event as it was last seen, also those that were deleted since, and when each ran.
    QHash<QUuid, ScheduledEvent> seen;
    QSet<QUuid> gone;
    QHash<QUuid, double> ran;
};

} // namespace amvon
