#include "Schedule.h"
#include "Core/System.h"
#include <algorithm>
#include <cmath>

namespace amvon {

QJsonValue ScheduledEvent::When::toJson() const
{
    if (!isWeekly) return QJsonObject{{QStringLiteral("once"), QJsonObject{{QStringLiteral("_0"), once.toJson()}}}};
    QJsonArray d;
    for (const int x : days) d.append(x);
    return QJsonObject{{QStringLiteral("weekly"), QJsonObject{{QStringLiteral("days"), d}, {QStringLiteral("hour"), hour}, {QStringLiteral("minute"), minute}, {QStringLiteral("second"), second}}}};
}
bool ScheduledEvent::When::fromJson(const QJsonValue &j)
{
    const auto [name, o] = json::theCase(j);
    When w;
    if (name == QStringLiteral("once")) { if (!w.once.fromJson(o[QStringLiteral("_0")])) return false; }
    else if (name == QStringLiteral("weekly")) {
        w.isWeekly = true;
        for (const auto &d : o[QStringLiteral("days")].toArray()) if (const int n = d.toInt(); n >= 1 && n <= 7) w.days.insert(n);
        w.hour = qBound(0, o[QStringLiteral("hour")].toInt(), 23);
        w.minute = qBound(0, o[QStringLiteral("minute")].toInt(), 59);
        w.second = qBound(0, o[QStringLiteral("second")].toInt(), 59);
    } else return false;
    *this = w;
    return true;
}

std::optional<double> ScheduledEvent::next(double after, const QTimeZone &zone) const
{
    if (!when.isWeekly) return when.once.seconds > after ? std::optional(when.once.seconds) : std::nullopt;
    if (when.days.empty()) return std::nullopt;
    const QDate first = QDateTime::fromMSecsSinceEpoch(qint64(std::floor(after * 1000)), zone).date();
    // A time skipped in spring runs when the clock jumps past it; a time that comes twice in autumn runs the first time.
    for (int i = -1; i < 9; ++i) {
        const auto day = first.addDays(i);
        if (!when.days.contains(weekday(day))) continue;
        if (const double t = double(momentOf(day, when.seconds(), zone).toMSecsSinceEpoch()) / 1000; t > after) return t;
    }
    return std::nullopt;
}
std::optional<double> ScheduledEvent::latest(double from, double to, const QTimeZone &zone) const
{
    std::optional<double> hit;
    for (double at = from; at < to;) {
        const auto n = next(at, zone);
        if (!n || *n > to) break;
        hit = n;
        at = *n;
    }
    return hit;
}
std::optional<double> ScheduledEvent::due(double now, double limit, const QTimeZone &zone) const
{
    if (!isOn || !command) return std::nullopt;
    return latest(std::max({since.seconds, lastRun ? lastRun->seconds : WallTime::never().seconds, now - limit - 0.001}), now, zone);
}

Scheduler::Scheduler(Workspace &ws, double limit, QObject *parent) : QObject(parent), store(ws, QStringLiteral("schedule")), late(limit)
{
    timer.setSingleShot(true);
    timer.setTimerType(Qt::PreciseTimer);
    connect(&timer, &QTimer::timeout, this, &Scheduler::check);
    connect(&store, &StoreBase::changed, this, [this] { emit changed(); check(); }, Qt::QueuedConnection);
    auto *system = SystemEvents::shared();
    connect(system, &SystemEvents::woke, this, &Scheduler::check);
    connect(system, &SystemEvents::clockChanged, this, &Scheduler::check);
    connect(system, &SystemEvents::zoneChanged, this, &Scheduler::check);
    settle(now());
}
void Scheduler::setLimit(double v)
{
    if (v == late) return;
    late = v;
    emit limitChanged();
}
/// An event that is turned on, moved to another time or brought back does not make up for what it missed until now, and undo does not let one run twice.
void Scheduler::settle(double now)
{
    store.edit([&](auto &l) {
        for (auto &e : l) {
            if (const auto t = ran.constFind(e.id); t != ran.cend() && *t > (e.lastRun ? e.lastRun->seconds : WallTime::never().seconds)) e.lastRun = WallTime{*t};
            const auto was = seen.constFind(e.id);
            if (was == seen.cend()) continue;
            const bool isNew = gone.contains(e.id) || was->when != e.when || (e.isOn && !was->isOn) || (!was->command && e.command);
            e.since.seconds = std::max(e.since.seconds, isNew ? now : was->since.seconds);
        }
    });
    for (auto i = seen.cbegin(); i != seen.cend(); ++i) gone.insert(i.key());
    for (const auto &e : store.items()) { seen.insert(e.id, e); gone.remove(e.id); }
}
void Scheduler::check()
{
    if (checking) return;
    checking = true;
    const double t = now();
    settle(t);
    const auto z = zone();
    struct Due { ScheduledEvent event; double time; };
    QList<Due> due;
    for (const auto &e : store.items()) if (const auto d = e.due(t, late, z)) due.append({e, *d});
    std::stable_sort(due.begin(), due.end(), [](const auto &a, const auto &b) { return a.time < b.time; });
    // Marked before running, so a command that takes long or fails cannot start twice.
    if (!due.isEmpty()) {
        store.edit([&](auto &l) { for (auto &e : l) if (std::any_of(due.begin(), due.end(), [&](const auto &d) { return d.event.id == e.id; })) { e.lastRun = WallTime{t}; if (!e.when.isWeekly) e.isOn = false; } });
        for (const auto &d : std::as_const(due)) { ran.insert(d.event.id, t); if (const auto *e = store.find(d.event.id)) seen.insert(e->id, *e); }
        store.flush(); // a computer that crashes and starts again must not run it a second time
    }
    for (const auto &d : std::as_const(due)) {
        const auto &c = *d.event.command;
        const bool ok = run(c);
        done.prepend({t, (d.event.name.isEmpty() ? title(c) : d.event.name) + (t - d.time > 2 ? QStringLiteral(", late") : QString()) + (ok ? QString() : QStringLiteral(": could not run")), ok});
    }
    if (done.size() > 50) done.resize(50);
    const auto before = coming;
    coming.reset();
    for (const auto &e : store.items()) if (e.isOn && e.command) if (const auto n = e.next(t, z)) coming = coming ? std::min(*coming, *n) : *n;
    checking = false;
    // The hourly look covers changes of the clock nobody announced.
    if (coming) timer.start(int(std::min(3600000.0, std::max(1.0, std::ceil((*coming - t) * 1000))))); else timer.stop();
    if (!due.isEmpty() || coming != before) emit changed();
}
QList<Scheduler::Coming> Scheduler::upcoming(int n, double after) const
{
    const auto z = zone();
    QList<Coming> out;
    for (const auto &e : store.items()) {
        if (!e.isOn || !e.command) continue;
        double at = after;
        for (int i = 0; i < n; ++i) { const auto t = e.next(at, z); if (!t) break; out.append({e, *t}); at = *t; }
    }
    std::stable_sort(out.begin(), out.end(), [](const auto &a, const auto &b) { return a.time < b.time; });
    return out.mid(0, n);
}

} // namespace amvon
