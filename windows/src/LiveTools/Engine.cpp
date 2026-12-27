#include "Engine.h"
#include "Commands.h"
#include "Core/System.h"
#include "Render/LiveValues.h"
#include <cmath>

namespace amvon {

using Phase = TimerRun::Phase;
using Type = TimerSpec::Kind::Type;

LiveEngine::LiveEngine(AppContext *c, LiveToolsSettings *s, Problems *p, LiveClock *k, bool byItself, QObject *parent) : QObject(parent), context(c), settings(s), problems(p), clock(k), runsByItself(byItself)
{
    wake.setSingleShot(true);
    wake.setTimerType(Qt::PreciseTimer);
    connect(&wake, &QTimer::timeout, this, &LiveEngine::update);
    connect(live(), &LiveState::propsChanged, this, &LiveEngine::noteProps);
    auto later = [this] { schedule(); };
    connect(&ws()->timers, &StoreBase::changed, this, later);
    connect(&ws()->props, &StoreBase::changed, this, later);
    connect(&ws()->screens, &StoreBase::changed, this, later);
    connect(settings, &LiveToolsSettings::changed, this, later);
    connect(live(), &LiveState::shownTimerChanged, this, later);
    // A slide may show parts of a second.
    connect(live(), &LiveState::slideChanged, this, later);
    connect(live(), &LiveState::announcementChanged, this, later);
    if (runsByItself) {
        auto *system = SystemEvents::shared();
        connect(system, &SystemEvents::woke, this, later);
        connect(system, &SystemEvents::clockChanged, this, later);
        connect(system, &SystemEvents::zoneChanged, this, [this] { retarget(); schedule(); });
    }
    update();
}
void LiveEngine::noteProps()
{
    const auto &now = live()->props();
    for (const auto &id : std::as_const(shownProps)) if (!now.contains(id)) deadlines.remove(id);
    for (const auto &id : now)
        if (!shownProps.contains(id) || !deadlines.contains(id))
            if (const auto *p = ws()->props.find(id); p && p->autoClearAfter.value_or(0) > 0) deadlines.insert(id, clock->uptime() + *p->autoClearAfter);
    shownProps = now;
    schedule();
}

// MARK: Timers

const TimerSpec *LiveEngine::spec(const QUuid &id) const { return ws()->timers.find(id); }
std::optional<double> LiveEngine::value(const QUuid &id) const { const auto *s = spec(id); return s ? timing::value(*s, run(id), clock->now(), clock->uptime()) : std::nullopt; }
bool LiveEngine::timer(const QUuid &id, Command::TimerCommand c)
{
    const auto *found = spec(id);
    if (!found) return false;
    const TimerSpec s = *found;
    TimerRun r = run(id);
    const double now = clock->now(), up = clock->uptime();
    switch (c) {
    case Command::TimerCommand::Start:
        if (r.phase == Phase::Running) return true;
        if (r.phase == Phase::Finished) r = {};
        if (s.kind.type == Type::Until) {
            if (r.phase != Phase::Paused || !r.target || (*r.target <= now && !s.allowsOverrun)) r.target = timing::target(s.kind.seconds, now, s.allowsOverrun, clock->zone());
            r.held.reset();
        } else r.since = up;
        r.phase = Phase::Running;
        break;
    case Command::TimerCommand::Stop:
        if (r.phase != Phase::Running) return true;
        if (r.target) r.held = *r.target - now;
        if (r.since) r.banked += qMax(0.0, up - *r.since);
        r.since.reset();
        r.phase = Phase::Paused;
        break;
    case Command::TimerCommand::Reset: r = {}; break;
    }
    if (r == TimerRun()) all.remove(id); else all.insert(id, r);
    update();
    emit runsChanged();
    return true;
}
void LiveEngine::allTimers(Command::TimerCommand c) { const auto l = ws()->timers.items(); for (const auto &t : l) timer(t.id, c); }
void LiveEngine::adjust(const QUuid &id, double by)
{
    const auto *found = spec(id);
    const auto v = value(id);
    if (!found || !v) return;
    const TimerSpec s = *found;
    TimerRun r = run(id);
    if (r.phase == Phase::Finished) {
        const auto left = timing::remaining(s, *v + by);
        if (!left || *left <= 0) return;
        if (s.kind.type == Type::Until) { r.target = clock->now() - r.shift; r.held.reset(); } else r.since = clock->uptime();
        r.phase = Phase::Running;
    }
    r.shift += by;
    if (r.phase != Phase::Running && (!s.allowsOverrun || !timing::countsDown(s)) && *v + by < 0) r.shift -= *v + by;
    if (r == TimerRun()) all.remove(id); else all.insert(id, r);
    update();
    emit runsChanged();
}
void LiveEngine::retarget()
{
    for (const auto &s : ws()->timers.items())
        if (s.kind.type == Type::Until) if (const auto i = all.find(s.id); i != all.end() && i->phase == Phase::Running) i->target = timing::target(s.kind.seconds, clock->now(), s.allowsOverrun, clock->zone());
}
// What a settings change means for a timer that is already in motion.
void LiveEngine::reconcile(const TimerSpec &s, TimerRun &r)
{
    const auto old = kinds.constFind(s.id);
    if (old != kinds.constEnd() && *old == s.kind) return;
    const auto before = old == kinds.constEnd() ? std::nullopt : std::optional(*old);
    kinds.insert(s.id, s.kind);
    if (!before || r.phase == Phase::Idle) return;
    if (before->type != s.kind.type) r = {};
    else if (s.kind.type != Type::Until) { if (r.phase == Phase::Finished) r = {}; }
    else if (r.phase == Phase::Running) r.target = timing::target(s.kind.seconds, clock->now(), s.allowsOverrun, clock->zone());
    else r = {};
}
void LiveEngine::finish(const TimerSpec &s, TimerRun &r, double now, double uptime) const
{
    if (r.phase != Phase::Running || s.allowsOverrun) return;
    const auto v = timing::value(s, r, now, uptime);
    const auto left = v ? timing::remaining(s, *v) : std::nullopt;
    if (!left || *left > 0.0005) return;
    r.phase = Phase::Finished;
    r.since.reset();
    r.target.reset();
    switch (s.kind.type) {
    case Type::Countdown: r.banked = s.kind.seconds + r.shift; break;
    case Type::Elapsed: r.banked = s.kind.to.value_or(0) - s.kind.seconds - r.shift; break;
    case Type::Until: r.held = -r.shift; break;
    }
}

// MARK: On the screen

bool LiveEngine::show(const QUuid &id, bool on)
{
    if (!on) { if (live()->shownTimer() && live()->shownTimer()->id == id) live()->setShownTimer({}); return true; }
    const auto *s = spec(id);
    if (!s) return false;
    // A time of day has nothing to show before it runs, and nothing to wait for either.
    if (s->kind.type == Type::Until && run(id).phase == Phase::Idle) { timer(id, Command::TimerCommand::Start); s = spec(id); }
    if (s) draw(*s);
    return true;
}
void LiveEngine::draw(const TimerSpec &s)
{
    const Face f{s.id, s.name, settings->config().timerLook, propArt::canvas(*ws())};
    const auto &on = live()->shownTimer();
    if (face && *face == f && on && on->id == s.id) return;
    face = f;
    live()->setShownTimer(LiveTimer{s.id, timerArt::slide(f.look, s, f.size), f.look.transition});
}
void LiveEngine::showProp(const QUuid &id, bool on)
{
    auto now = live()->props();
    if (!on) { if (now.removeAll(id)) live()->setProps(now); return; }
    if (!ws()->props.find(id)) { problems->report(Problems::Problem::missing(QStringLiteral("prop"), text(id))); return; }
    // Shown again, it stays its whole time again.
    deadlines.remove(id);
    shownProps.removeAll(id);
    if (settings->config().onePropAtATime) now = {id};
    else if (!now.contains(id)) now.append(id);
    if (now == live()->props()) noteProps(); else live()->setProps(now);
}

// MARK: Working out the present

const LiveEngine::Shows &LiveEngine::shows(const PropSpec &p)
{
    auto &k = known[p.id];
    if (k.slide.constData() != p.slide.constData() || k.slide.size() != p.slide.size()) { const auto s = propArt::slide(p.slide); k = {p.slide, LiveValues::showsTenths(s), propArt::showsClock(s)}; }
    return k;
}
bool LiveEngine::needsTenths()
{
    // Its look says so only in files made elsewhere, and reading it takes time: once for every slide.
    auto check = [](const std::optional<LiveSlide> &s, std::optional<QUuid> &seen, bool &answer) {
        const auto stamp = s ? std::optional(s->stamp) : std::nullopt;
        if (stamp == seen) return answer;
        seen = stamp;
        return answer = s && (LiveValues::showsTenths(s->slide) || (s->next && LiveValues::showsTenths(*s->next)));
    };
    const bool a = check(live()->slide(), slideSeen, slideTenths), b = check(live()->announcement(), announcementSeen, announcementTenths);
    if (a || b) return true;
    for (const auto &id : live()->props()) if (const auto *p = ws()->props.find(id); p && shows(*p).tenths) return true;
    return false;
}
void LiveEngine::update()
{
    const double now = clock->now(), up = clock->uptime();
    double next = std::numeric_limits<double>::infinity();
    QHash<QUuid, QString> words;
    QHash<QUuid, double> seconds;
    QHash<QUuid, ProColor> colors;
    QHash<QUuid, TimerRun> runs;
    const bool tenths = needsTenths();
    const auto timers = ws()->timers.items();
    for (const auto &s : timers) {
        TimerRun r = run(s.id);
        reconcile(s, r);
        finish(s, r, now, up);
        if (r != TimerRun()) runs.insert(s.id, r);
        const auto v = timing::value(s, r, now, up);
        if (!v) { words.insert(s.id, QString()); continue; }
        const auto style = settings->style(s.id);
        const auto left = timing::remaining(s, *v);
        const bool down = timing::countsDown(s);
        words.insert(s.id, timing::text(*v, style.format, down));
        seconds.insert(s.id, timing::rounded(*v, tenths, down));
        if (r.phase != Phase::Idle) if (const auto c = timing::color(left, style)) colors.insert(s.id, *c);
        if (r.phase == Phase::Running) {
            next = qMin(next, timing::untilChange(*v, left, style, down));
            // Slides from ProPresenter show timers in a format of their own, down to parts of a second.
            if (tenths || (style.format == TimerFormat::HoursMinutes && live()->slide())) {
                TimerStyle own;
                own.format = tenths ? TimerFormat::Tenths : TimerFormat::Automatic;
                next = qMin(next, timing::untilChange(*v, {}, own, down));
            }
        }
    }
    kinds.removeIf([&](const auto &k) { return !words.contains(k.key()); });
    const bool moved = runs != all;
    all = runs;
    live()->setTimerSeconds(seconds);
    live()->setTimerColor(colors);
    live()->setTimerText(words);
    if (moved) emit runsChanged();
    if (const auto on = live()->shownTimer()) { if (const auto *s = spec(on->id)) draw(*s); else live()->setShownTimer({}); }

    // Props that leave by themselves, and those that were deleted.
    QList<QUuid> props;
    for (const auto &id : live()->props()) { const auto d = deadlines.constFind(id); if ((d == deadlines.constEnd() || *d > up + 0.0005) && ws()->props.find(id)) props.append(id); }
    deadlines.removeIf([&](const auto &d) { return d.value() <= up + 0.0005; });
    live()->setProps(props);
    for (const double d : std::as_const(deadlines)) next = qMin(next, d - up);

    // A clock is filled in while drawing, so outputs only need a nudge when the minute changes.
    bool showsClock = false;
    for (const auto &id : live()->props()) if (const auto *p = ws()->props.find(id); p && shows(*p).clock) showsClock = true;
    if (showsClock) {
        const qint64 shown = qint64(std::floor(now / 60));
        if (minute && *minute != shown) emit live()->timersTicked();
        minute = shown;
        next = qMin(next, 60 - std::fmod(now, 60) + 0.002);
    } else minute.reset();
    schedule(next);
}
void LiveEngine::schedule(double delay)
{
    if (!runsByItself) return;
    if (!std::isfinite(delay)) { wake.stop(); exact.reset(); return; }
    if (delay > 0 && !exact) exact = keepTimersExact("Live timers are running");
    // Never too early: a moment before the full second the old text would still be right.
    wake.start(delay > 0 ? int(qMin(std::ceil(delay * 1000) + 1, 3.6e6)) : 0);
}

// MARK: Macros

bool MacroRunner::run(const QString &id, const QString &name)
{
    const auto &list = context->workspace()->macros.items();
    const auto *found = macros::find(id, name, list);
    if (!found) { problems->report(Problems::Problem::missingMacro(id, name)); return false; }
    const MacroSpec m = *found; // the list may change while its commands run
    // The macro may come back through another macro or through a slide it shows.
    if (running.contains(m.id)) {
        QStringList chain;
        for (const auto &r : std::as_const(running)) if (const auto *x = context->workspace()->macros.find(r)) chain.append(x->name);
        chain.append(m.name);
        problems->report({QStringLiteral("loop/") + m.id, QStringLiteral("Macro “%1” starts itself").arg(m.name), QStringLiteral("The repeat was skipped: %1.").arg(chain.join(QStringLiteral(" → "))), {}, {}});
        return true;
    }
    if (running.isEmpty()) { budget = limit; emit started(m.id); }
    running.append(m.id);
    struct Done { QStringList &l; ~Done() { l.removeLast(); } } done{running};
    for (qsizetype i = 0; i < m.commands.size(); ++i) {
        const auto &c = m.commands[i];
        if (budget <= 0) {
            problems->report({QStringLiteral("limit/") + running.first(), QStringLiteral("Macro “%1” was stopped").arg(m.name), QStringLiteral("It ran more than %1 commands through other macros.").arg(limit), {}, {}});
            return true;
        }
        --budget;
        auto report = [&](const QString &why) {
            problems->report({QStringLiteral("command/%1/%2/%3").arg(m.id, QString::number(i), why), QStringLiteral("Macro “%1” could not do everything").arg(m.name),
                              QStringLiteral("Step %1 (%2): %3").arg(QString::number(i + 1), commands::title(commands::kind(c)).toLower(), why), {}, {}});
        };
        if (c.kind != Command::Kind::Macro) if (const QString why = commands::problem(c, *context); !why.isEmpty()) { report(why); continue; }
        if (!context->commands()->run(c) && commands::failureMatters(c)) report(commands::failure(c));
    }
    return true;
}

} // namespace amvon
