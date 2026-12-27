#pragma once
#include "Core/SlideActions.h"
#include "LiveTools/Tools.h"
#include "Tests.h"

namespace amvon {

/// Time that moves only when a test says so.
class FakeClock : public LiveClock {
public:
    explicit FakeClock(const char *iso = "2026-03-10T10:00:00", const char *zone = "Europe/Moscow") : where(QByteArray(zone))
    {
        const auto t = QDateTime::fromString(QString::fromLatin1(iso), Qt::ISODate);
        wall = double(QDateTime(t.date(), t.time(), where).toSecsSinceEpoch());
    }
    double now() const override { return wall; }
    double uptime() const override { return up; }
    QTimeZone zone() const override { return where; }
    /// Both clocks run.
    void pass(double s) { wall += s; up += s; }
    double wall = 0, up = 1000;
    QTimeZone where;
};

struct Bench {
    QTemporaryDir folder;
    std::unique_ptr<Workspace> workspace;
    std::unique_ptr<AppContext> context;
    FakeClock *clock;
    std::unique_ptr<LiveTools> tools;

    explicit Bench(const FakeClock &c = FakeClock(), const QString &root = {}) : workspace(std::make_unique<Workspace>(root.isEmpty() ? folder.path() : root)), context(std::make_unique<AppContext>(workspace.get()))
    {
        auto own = std::make_unique<FakeClock>(c);
        clock = own.get();
        tools = std::make_unique<LiveTools>(context.get(), std::move(own), false);
    }
    LiveState &live() const { return *context->live(); }
    Workspace &ws() const { return *workspace; }
    LiveEngine &engine() const { return *tools->engine; }
    const QList<Problems::Problem> &problems() const { return tools->problemsSeen->items(); }
    QUuid add(const TimerSpec::Kind &kind, bool overrun = false, TimerFormat format = TimerFormat::Automatic)
    {
        TimerSpec t;
        t.name = QStringLiteral("Timer %1").arg(ws().timers.items().size() + 1);
        t.kind = kind;
        t.allowsOverrun = overrun;
        ws().timers.edit([&](auto &l) { l.append(t); });
        TimerStyle s;
        s.format = format;
        tools->settings->setStyle(s, t.id);
        engine().update();
        return t.id;
    }
    QUuid prop(const QString &name = QStringLiteral("Prop"), std::optional<double> clear = {})
    {
        PropSpec p;
        p.name = name;
        p.slide = propArt::text(name, ProSize(1920, 1080)).raw.encoded();
        p.autoClearAfter = clear;
        ws().props.edit([&](auto &l) { l.append(p); });
        return p.id;
    }
    QString text(const QUuid &id) const { return live().timerText().value(id, QStringLiteral("none")); }
    std::optional<ProColor> color(const QUuid &id) const { const auto &c = live().timerColor(); return c.contains(id) ? std::optional(c.value(id)) : std::nullopt; }
    TimerRun::Phase phase(const QUuid &id) const { return engine().run(id).phase; }
    void pass(double s) const { clock->pass(s); engine().update(); }
    bool run(const Command &c) const { return context->commands()->run(c); }
    /// A command that leaves a trace: it shows a prop with this name, which is made on the way.
    Command sign(const QString &name) { for (const auto &p : ws().props.items()) if (p.name == name) return Command::prop(p.id, true); return Command::prop(prop(name), true); }
    QStringList signs() const { QStringList r; for (const auto &id : live().props()) if (const auto *p = ws().props.find(id)) r.append(p->name); return r; }
    /// Lets the first slide of a song run something.
    void addAction(PresentationDocument *d, const Command &c) const
    {
        const auto a = actions::action(c, ws());
        QVERIFY(a);
        d->edit(QStringLiteral("Add"), [&](ProPresentation &p) { p.cues[0].setActions(p.cues[0].actions() + QList<ProAction>{*a}); });
    }
    MacroSpec macro(const QString &name, const QList<Command> &commands)
    {
        MacroSpec m;
        m.name = name;
        m.commands = commands;
        ws().macros.edit([&](auto &l) { l.append(m); });
        return m;
    }
};
inline Command call(const MacroSpec &m) { return Command::macro(m.id, m.name); }
inline Command start(const QUuid &t) { return Command::timer(t, Command::TimerCommand::Start); }
inline Command stop(const QUuid &t) { return Command::timer(t, Command::TimerCommand::Stop); }
inline Command reset(const QUuid &t) { return Command::timer(t, Command::TimerCommand::Reset); }
using Kind = TimerSpec::Kind;

} // namespace amvon
