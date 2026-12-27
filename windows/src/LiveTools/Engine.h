#pragma once
#include "Config.h"
#include "Problems.h"
#include "PropArt.h"
#include <QTimer>

namespace amvon {

/// Runs timers, the timer shown over the slides, props that leave by themselves and the clock on props.
/// It sleeps until the next moment something visible changes, then works everything out from the clock again. While nothing runs, it does nothing.
class LiveEngine : public QObject {
    Q_OBJECT
public:
    LiveEngine(AppContext *context, LiveToolsSettings *settings, Problems *problems, LiveClock *clock, bool runsByItself, QObject *parent = nullptr);

    const TimerSpec *spec(const QUuid &id) const;
    TimerRun run(const QUuid &id) const { return all.value(id); }
    const QHash<QUuid, TimerRun> &runs() const { return all; }
    /// Seconds on the timer now.
    std::optional<double> value(const QUuid &id) const;
    /// False when there is no such timer.
    bool timer(const QUuid &id, Command::TimerCommand c);
    void allTimers(Command::TimerCommand c);
    /// Gives a timer more or less time without touching its settings; reset takes it back.
    void adjust(const QUuid &id, double by);
    /// Over the slides. One timer at a time: they share a look, so they would share a place too.
    bool show(const QUuid &timer, bool on);
    void showProp(const QUuid &id, bool on);
    void update();
    /// Something may be different: works it out a moment later, once for many changes.
    void schedule(double delay = 0);
    /// True while nothing moves and nobody has to be woken.
    bool isAsleep() const { return !wake.isActive(); }
signals:
    /// A timer was started, stopped, reset, or ended.
    void runsChanged();
private:
    void noteProps();
    void retarget();
    void reconcile(const TimerSpec &s, TimerRun &r);
    void finish(const TimerSpec &s, TimerRun &r, double now, double uptime) const;
    void draw(const TimerSpec &s);
    struct Shows { QByteArray slide; bool tenths = false, clock = false; };
    const Shows &shows(const PropSpec &p);
    bool needsTenths();
    LiveState *live() const { return context->live(); }
    Workspace *ws() const { return context->workspace(); }

    AppContext *context;
    LiveToolsSettings *settings;
    Problems *problems;
    LiveClock *clock;
    const bool runsByItself;
    QHash<QUuid, TimerRun> all;
    QHash<QUuid, TimerSpec::Kind> kinds;
    /// Uptime at which a prop goes away by itself.
    QHash<QUuid, double> deadlines;
    QList<QUuid> shownProps;
    QHash<QUuid, Shows> known;
    std::optional<QUuid> slideSeen;
    std::optional<QUuid> announcementSeen;
    bool slideTenths = false, announcementTenths = false;
    std::optional<qint64> minute;
    QTimer wake;
    std::shared_ptr<void> exact;
    /// What the shown timer was drawn from, so its slide is only made again when that changes.
    struct Face { QUuid id; QString name; TimerLook look; ProSize size; bool operator==(const Face &) const = default; };
    std::optional<Face> face;
};

/// Runs macros: in order, never in a circle, and says what went wrong.
class MacroRunner : public QObject {
    Q_OBJECT
public:
    static constexpr int limit = 500;
    MacroRunner(AppContext *context, Problems *problems, QObject *parent = nullptr) : QObject(parent), context(context), problems(problems) {}
    /// False when there is no such macro.
    bool run(const QString &id, const QString &name);
signals:
    /// The user, a slide or a control started this macro; those it calls are not told.
    void started(const QString &id);
private:
    AppContext *context;
    Problems *problems;
    QStringList running;
    int budget = 0;
};

} // namespace amvon
