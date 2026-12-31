#include "Automation/Interface/DateWords.h"
#include "Desk.h"
#include <cmath>

using namespace amvon;
using Kind = NetworkServer::State::Kind;

namespace {
/// Three slides on a timeline of twenty seconds.
void fill(Desk &d, PresentationDocument *doc)
{
    d.model->player.usesTimer = false;
    d.model->player.open(doc->path());
    d.model->player.edit(QStringLiteral("Fill"), [&](Timeline &t) {
        t.length = 20;
        for (int i = 0; i < 3; ++i) { TimelineCue c; c.time = i * 5; c.command = Command::slide(doc->path(), doc->sequence()[i].cue.id()); t.cues.append(c); }
    });
}
}

class SettingsPageTests : public QObject {
    Q_OBJECT
private slots:
    void openWithoutComplaints_data() { QTest::addColumn<QString>("file"); for (const char *f : {"NetworkSettings", "MidiSettings", "OscSettings", "TimecodeWindow", "CalendarWindow", "TimelineWindow"}) QTest::newRow(f) << QString::fromLatin1(f); }
    void openWithoutComplaints() { QFETCH(QString, file); Desk d; d.open(qPrintable(file)); QCOMPARE(d.warnings, QStringList()); }

    // MARK: Settings

    void switchesTheWebRemoteOn()
    {
        Desk d; d.model->change([](auto &a) { a.network.place = QStringLiteral("lo0"); a.network.port = 0; });
        d.open("NetworkSettings", {640, 900}); QVERIFY(d.says(QStringLiteral("Off"))); QVERIFY(!d.says(QStringLiteral("Stage view:")));
        QVERIFY(d.click(QStringLiteral("Control the show from a browser")));
        QVERIFY(until([&] { return d.model->serverState().kind == Kind::Running && !d.model->isMaking(Role::Control); })); d.settle();
        const auto code = d.model->code(Role::Control); QVERIFY(!code.isEmpty()); QVERIFY(d.says(code)); QVERIFY(d.says(QStringLiteral("On, nobody is connected"))); QVERIFY(d.says(QStringLiteral("Stage view: http://127.0.0.1:")));
        QVERIFY(d.says(QStringLiteral("The picture includes the code")));
        QVERIFY(d.click(QStringLiteral("Copy code"))); QCOMPARE(d.copied, code);
        QVERIFY(d.click(QStringLiteral("Make a code"))); QVERIFY(until([&] { return !d.model->code(Role::View).isEmpty(); })); d.settle(); QVERIFY(d.has(QStringLiteral("View only")));
        // A password instead, eight characters at least.
        QVERIFY(d.click(QStringLiteral("More for view only"))); d.fade(); QVERIFY(d.click(QStringLiteral("Use a password…"))); d.fade();
        d.type(QStringLiteral("short")); d.key(Qt::Key_Return); QVERIFY(d.model->settings().access.view->isCode);
        d.type(QStringLiteral(" no more")); d.key(Qt::Key_Return); QVERIFY(until([&] { return d.model->settings().access.view && !d.model->settings().access.view->isCode; })); d.fade(); QVERIFY(d.says(QStringLiteral("Password is set")));
        QVERIFY(d.click(QStringLiteral("More for view only"))); d.fade(); QVERIFY(d.click(QStringLiteral("Turn off"))); d.fade(); QVERIFY(!d.model->settings().access.view);
        d.model->auth.issue(Role::Control, QStringLiteral("Phone <b>one</b>")); d.model->auth.issue(Role::Control, QStringLiteral("Tablet")); d.settle(); QVERIFY(until([&] { d.settle(); return d.named(QStringLiteral("Forget")).size() == 2; }));
        QVERIFY(d.click(QStringLiteral("Forget"))); QCOMPARE(d.model->settings().access.devices.size(), 1); QVERIFY(!d.has(QStringLiteral("Forget all devices…")));
        QCOMPARE(d.warnings, QStringList());
    }
    void takesAPortWhenTypingEnds()
    {
        Desk d; d.open("NetworkSettings", {640, 700}); const int before = d.model->settings().network.port;
        QVERIFY(d.click(QStringLiteral("Port"))); d.key(Qt::Key_A, Qt::ControlModifier); d.type(QStringLiteral("80")); QCOMPARE(d.model->settings().network.port, before); d.key(Qt::Key_Return); QCOMPARE(d.model->settings().network.port, before); QVERIFY(d.says(QString::number(before))); // too low
        d.key(Qt::Key_A, Qt::ControlModifier); d.type(QStringLiteral("9000")); QCOMPARE(d.model->settings().network.port, before); d.key(Qt::Key_Return); QCOMPARE(d.model->settings().network.port, 9000);
    }
    void explainsTheFirewall()
    {
        Desk d; d.model->askFirewall = [] { FirewallState f; f.rule = FirewallState::Rule::Blocked; f.fits = false; return f; };
        d.open("NetworkSettings", {640, 700}); QVERIFY(until([&] { d.settle(); return d.says(QStringLiteral("keeps other devices away")); })); QVERIFY(d.has(QStringLiteral("Firewall settings…")));
        d.model->change([](auto &a) { a.network.place = QStringLiteral("lo0"); }); d.settle(); QVERIFY(!d.says(QStringLiteral("keeps other devices away")));
        QCOMPARE(d.warnings, QStringList());
    }
    void midiLinesAreTakenBack()
    {
        Desk d; auto &m = *d.model; const auto lines = [&] { return m.settings().midi.mappings; }; d.open("MidiSettings", {640, 900});
        QVERIFY(d.click(QStringLiteral("Add a line"))); QCOMPARE(lines().size(), 1); QCOMPARE(lines()[0].number, 60); QVERIFY(d.click(QStringLiteral("Number"))); for (int i = 0; i < 4; ++i) d.key(Qt::Key_Up); d.key(Qt::Key_Return); QCOMPARE(lines()[0].number, 64);
        d.key(Qt::Key_Z, Qt::ControlModifier); QCOMPARE(lines()[0].number, 60); // steps at once are one
        QVERIFY(d.click(QStringLiteral("Delete this line"))); QVERIFY(lines().isEmpty()); QCOMPARE(d.c()->ui()->notices()->current().value(QStringLiteral("text")).toString(), QStringLiteral("Deleted a line.")); d.key(Qt::Key_Z, Qt::ControlModifier); QCOMPARE(lines().size(), 1); d.key(Qt::Key_Z, Qt::ControlModifier); QVERIFY(lines().isEmpty());
        QCOMPARE(d.warnings, QStringList());
    }
};
AMVON_TEST(SettingsPageTests)

class ControlPageTests : public QObject {
    Q_OBJECT
private slots:
    void mapsMidi()
    {
        Desk d; d.open("MidiSettings", {640, 700}); QVERIFY(d.says(QStringLiteral("Nothing is mapped yet")));
        const auto &maps = d.model->settings().midi.mappings;
        QVERIFY(d.click(QStringLiteral("Add a line"))); QCOMPARE(maps.size(), 1); QCOMPARE(maps[0].number, 60);
        QVERIFY(d.click(QStringLiteral("Number"))); d.key(Qt::Key_Up); QCOMPARE(maps[0].number, 61); d.key(Qt::Key_A, Qt::ControlModifier); d.type(QStringLiteral("200")); d.key(Qt::Key_Return); QCOMPARE(maps[0].number, 127); // as far as it goes
        QVERIFY(d.click(QStringLiteral("Number")));
        d.key(Qt::Key_A, Qt::ControlModifier); d.type(QStringLiteral("40")); d.key(Qt::Key_Return); QCOMPARE(maps[0].number, 40); QVERIFY(d.click(QStringLiteral("Number"))); d.key(Qt::Key_Up); QCOMPARE(maps[0].number, 41);
        QVERIFY(d.click(QStringLiteral("Message"))); d.fade(); QVERIFY(d.click(QStringLiteral("Program"))); d.fade(); QCOMPARE(maps[0].kind, MidiMessage::Kind::Program); QVERIFY(d.says(QStringLiteral("42"))); // programs are counted from 1
        QVERIFY(d.click(QStringLiteral("Channel"))); d.fade(); QVERIFY(d.click(QStringLiteral("Channel 2"))); d.fade(); QCOMPARE(maps[0].channel, std::optional(2));
        // The list of actions, without a mouse: type, arrows, Return.
        QVERIFY(d.click(QStringLiteral("Action"))); d.fade(); d.key(Qt::Key_Down); d.key(Qt::Key_Return); d.fade(); QCOMPARE(maps[0].command, std::optional(Command::previousSlide()));
        QVERIFY(d.click(QStringLiteral("Action"))); d.fade(); d.type(QStringLiteral("clear everything")); d.key(Qt::Key_Return); d.fade(); QCOMPARE(maps[0].command, std::optional(Command::clearAll())); QVERIFY(!d.has(QStringLiteral("Search"))); 
        QVERIFY(d.click(QStringLiteral("Use this line"))); QVERIFY(!maps[0].isOn);
        QVERIFY(d.click(QStringLiteral("Delete this line"))); QVERIFY(maps.isEmpty());
        QCOMPARE(d.warnings, QStringList());
    }
    void allowsOscSenders()
    {
        Desk d; d.open("OscSettings", {640, 900}); const auto &allowed = d.model->settings().osc.allowed; QCOMPARE(allowed.size(), 1);
        QVERIFY(d.click(QStringLiteral("Address"))); d.type(QStringLiteral("not an address")); d.key(Qt::Key_Return); QCOMPARE(allowed.size(), 1);
        d.key(Qt::Key_A, Qt::ControlModifier); d.type(QStringLiteral("10.0.0.7")); QVERIFY(d.click(QStringLiteral("Add"))); QCOMPARE(allowed.last(), QStringLiteral("10.0.0.7"));
        QVERIFY(d.click(QStringLiteral("Remove 127.0.0.1"))); QCOMPARE(allowed, QStringList{QStringLiteral("10.0.0.7")});
        QVERIFY(!d.says(QStringLiteral("/amvon/"))); QVERIFY(d.click(QStringLiteral("What can be sent"))); d.fade(); QVERIFY(d.says(QStringLiteral("/amvon/next")));
        QCOMPARE(d.warnings, QStringList());
    }

};
AMVON_TEST(ControlPageTests)

class CalendarPageTests : public QObject {
    Q_OBJECT
private slots:
    void schedulesAnEvent()
    {
        Desk d; auto &store = d.model->scheduler.store; d.open("CalendarWindow"); QVERIFY(d.says(QStringLiteral("Nothing is scheduled")));
        d.key(Qt::Key_N, Qt::ControlModifier); QCOMPARE(store.items().size(), 1); QVERIFY(d.says(QStringLiteral("New event")));
        QVERIFY(d.click(QStringLiteral("Name"))); d.type(QStringLiteral("Doors open")); d.key(Qt::Key_Return); QCOMPARE(store.items()[0].name, QStringLiteral("Doors open"));
        QVERIFY(d.click(QStringLiteral("Action"))); d.fade(); d.type(QStringLiteral("next slide")); d.key(Qt::Key_Return); d.fade(); QCOMPARE(store.items()[0].command, std::optional(Command::nextSlide()));
        QVERIFY(d.click(QStringLiteral("By day of the week"))); QVERIFY(store.items()[0].when.isWeekly); const auto days = store.items()[0].when.days.size(); QCOMPARE(days, size_t(1));
        for (int i = 1; i <= 7; ++i) if (!store.items()[0].when.days.count(i)) { QVERIFY(d.click(DateWords::weekday(i))); break; }
        QCOMPARE(store.items()[0].when.days.size(), size_t(2));
        QVERIFY(d.click(QStringLiteral("Time"))); d.key(Qt::Key_A, Qt::ControlModifier); d.type(QStringLiteral("9:05")); d.key(Qt::Key_Return);
        QCOMPARE(store.items()[0].when.hour, 9); QCOMPARE(store.items()[0].when.minute, 5); QCOMPARE(store.items()[0].when.second, 0);
        d.window.activeFocusItem()->setProperty("cursorPosition", 0); d.key(Qt::Key_Up); QCOMPARE(store.items()[0].when.hour, 10); d.key(Qt::Key_Down); d.key(Qt::Key_Down); QCOMPARE(store.items()[0].when.hour, 8);
        d.key(Qt::Key_A, Qt::ControlModifier); d.type(QStringLiteral("25:99")); d.key(Qt::Key_Return); QCOMPARE(store.items()[0].when.hour, 8);
        d.sample(); QVERIFY(d.click(QStringLiteral("Run now"))); QVERIFY(d.live()->slide()); QVERIFY(d.says(QStringLiteral("Doors open")));
        QCOMPARE(d.warnings, QStringList());
    }
    void worksThroughTheListOfEvents()
    {
        Desk d; auto &store = d.model->scheduler.store; d.open("CalendarWindow");
        for (int i = 0; i < 3; ++i) { d.key(Qt::Key_N, Qt::ControlModifier); QVERIFY(d.click(QStringLiteral("Name"))); d.type(QStringLiteral("Event %1").arg(i)); d.key(Qt::Key_Return); }
        const auto names = [&] { QStringList l; for (const auto &e : store.items()) l.append(e.name.right(1)); return l.join(QString()); }; QCOMPARE(names(), QStringLiteral("012"));
        QVERIFY(d.click(QStringLiteral("Event 0"))); d.key(Qt::Key_Down); d.key(Qt::Key_Down); d.key(Qt::Key_Down); d.key(Qt::Key_Up); d.key(Qt::Key_Delete); QCOMPARE(names(), QStringLiteral("02"));
        QCOMPARE(d.c()->ui()->notices()->current().value(QStringLiteral("text")).toString(), QStringLiteral("Deleted “Event 1”.")); d.key(Qt::Key_Z, Qt::ControlModifier); QCOMPARE(names(), QStringLiteral("012")); d.key(Qt::Key_Y, Qt::ControlModifier); QCOMPARE(names(), QStringLiteral("02")); d.c()->ui()->notices()->dismiss();
        QVERIFY(d.click(QStringLiteral("Event 2"), Qt::RightButton)); d.fade(); QVERIFY(d.click(QStringLiteral("Move up"))); d.fade(); QCOMPARE(names(), QStringLiteral("20"));
        QVERIFY(d.click(QStringLiteral("Event 2"), Qt::RightButton)); d.fade(); QVERIFY(d.click(QStringLiteral("Duplicate"))); d.fade(); QCOMPARE(store.items().size(), 3);
        QVERIFY(d.click(QStringLiteral("Event 0 is on"))); { QStringList l; for (const auto &e : store.items()) l.append(e.name + (e.isOn ? QStringLiteral("+") : QStringLiteral("-"))); QCOMPARE(l.join(u' '), QStringLiteral("Event 2+ Event 2 copy+ Event 0-")); }
        // Dragged to the end.
        d.drag(d.centre(d.find(QStringLiteral("Event 2"))), {0, 115}); QCOMPARE(store.items().last().name, QStringLiteral("Event 2")); d.key(Qt::Key_Z, Qt::ControlModifier); QCOMPARE(store.items().first().name, QStringLiteral("Event 2"));
        // While a name is typed, Delete belongs to the field.
        QVERIFY(d.click(QStringLiteral("Event 0"))); QVERIFY(d.click(QStringLiteral("Name"))); d.window.activeFocusItem()->setProperty("cursorPosition", 0); d.key(Qt::Key_Delete); QCOMPARE(store.items().size(), 3); d.key(Qt::Key_Return); QCOMPARE(store.items()[2].name, QStringLiteral("vent 0"));
        QCOMPARE(d.warnings, QStringList());
    }

};
AMVON_TEST(CalendarPageTests)

class TimelinePageTests : public QObject {
    Q_OBJECT
private slots:
    void opensATimelineAndPlays()
    {
        Desk d; d.sample(); d.c()->documents()->setCurrent(nullptr); d.open("TimelineWindow"); QVERIFY(d.says(QStringLiteral("Choose a presentation")));
        QVERIFY(d.click(QStringLiteral("Choose…"))); d.fade(); d.type(QStringLiteral("samp")); d.key(Qt::Key_Return); d.fade(); QVERIFY(d.model->player.timeline()); QVERIFY(d.says(QStringLiteral("No cues yet")));
        auto &p = d.model->player; double now = 100; p.usesTimer = false; p.now = [&] { return now; };
        QVERIFY(d.click(QStringLiteral("Record"))); QVERIFY(p.isRecording()); d.key(Qt::Key_Space); QVERIFY(p.isPlaying()); now += 2; p.tick(); d.c()->commands()->run(Command::look(d.workspace->looks.items().first().id)); QVERIFY(until([&] { return p.timeline()->cues.size() == 1; }));
        now += 1; p.tick(); d.key(Qt::Key_Space); QVERIFY(!p.isPlaying()); d.settle(); QVERIFY(d.says(QStringLiteral("0:02.00"))); QVERIFY(d.says(QStringLiteral("1 cue"))); QVERIFY(d.says(QStringLiteral("Switch to look")));
        d.key(Qt::Key_Left, Qt::ControlModifier); QCOMPARE(p.position(), 0.0);
        QCOMPARE(d.warnings, QStringList());
        p.now = &steadySeconds;
    }
    void editsCues()
    {
        Desk d; fill(d, d.sample()); auto &p = d.model->player; d.open("TimelineWindow", {1000, 700}); const auto times = [&] { QStringList l; for (const auto &c : p.timeline()->cues) l.append(QString::number(c.time, 'f', 1)); return l.join(u' '); }; QCOMPARE(times(), QStringLiteral("0.0 5.0 10.0"));
        const auto second = QStringLiteral("0:05.00, Show “Sample”, slide 2"); QCOMPARE(d.named(second).size(), 2); // on the track and in the list
        // Dragged two seconds to the right on the track.
        auto *block = d.named(second).first(); const double perSecond = block->x() / 5; QVERIFY(perSecond > 10);
        d.drag(d.centre(block), {perSecond * 2, 3}); QCOMPARE(p.timeline()->cues.size(), 3); QVERIFY2(std::abs(p.timeline()->cues[1].time - 7) < 0.15, qPrintable(times()));
        d.key(Qt::Key_Z, Qt::ControlModifier); QCOMPARE(times(), QStringLiteral("0.0 5.0 10.0")); d.key(Qt::Key_Y, Qt::ControlModifier); QVERIFY(times() != QStringLiteral("0.0 5.0 10.0")); d.key(Qt::Key_Z, Qt::ControlModifier);
        // Another time in the list; nonsense is not taken.
        auto fields = d.named(QStringLiteral("Time")); QCOMPARE(fields.size(), 3); d.click(d.centre(fields[1])); d.key(Qt::Key_A, Qt::ControlModifier); d.type(QStringLiteral("0:06.5")); d.key(Qt::Key_Return); QVERIFY(!d.has(QStringLiteral("Search"))); QCOMPARE(times(), QStringLiteral("0.0 6.5 10.0"));
        d.click(d.centre(d.named(QStringLiteral("Time"))[1])); d.key(Qt::Key_A, Qt::ControlModifier); d.type(QStringLiteral("soon")); d.key(Qt::Key_Return); QCOMPARE(times(), QStringLiteral("0.0 6.5 10.0"));
        d.key(Qt::Key_Escape);
        // Choosing several, and deleting them.
        const auto first = d.named(QStringLiteral("0:00.00, Show “Sample”, slide 1")).last(), last = d.named(QStringLiteral("0:10.00, Show “Sample”, slide 3")).last();
        const auto edge = [&](QQuickItem *i) { return i->mapToScene(QPointF(i->width() - 4, 4)); };
        d.click(edge(first)); d.click(edge(last), Qt::LeftButton, Qt::ControlModifier); QVERIFY(d.says(QStringLiteral("2 of 3 chosen"))); d.key(Qt::Key_Delete); QCOMPARE(times(), QStringLiteral("6.5"));
        d.key(Qt::Key_Z, Qt::ControlModifier); QCOMPARE(times(), QStringLiteral("0.0 6.5 10.0"));
        // A cue where the line is.
        d.model->player.seek(3); d.settle(); QVERIFY(d.click(QStringLiteral("Add cue at 0:03.00"))); d.fade(); d.type(QStringLiteral("clear everything")); d.key(Qt::Key_Return); d.fade(); QCOMPARE(times(), QStringLiteral("0.0 3.0 6.5 10.0"));
        QVERIFY(d.click(QStringLiteral("0:06.50, Show “Sample”, slide 2"), Qt::RightButton)); d.fade(); QVERIFY(d.click(QStringLiteral("Play from here"))); d.fade(); QVERIFY(p.isPlaying()); QVERIFY(p.position() >= 6.5 && p.position() < 8); p.pause();
        QCOMPARE(d.warnings, QStringList());
    }
    void followsTimecodeFromAChosenMoment()
    {
        Desk d; fill(d, d.sample()); d.open("TimelineWindow"); QVERIFY(!d.has(QStringLiteral("Timecode at the beginning"))); QVERIFY(d.click(QStringLiteral("Follow timecode"))); QVERIFY(d.model->player.timeline()->followsTimecode);
        QVERIFY(d.click(QStringLiteral("Timecode at the beginning"))); d.key(Qt::Key_A, Qt::ControlModifier); d.type(QStringLiteral("01:00:10:00")); d.key(Qt::Key_Return); QCOMPARE(d.model->player.timeline()->timecodeStart, 3610.0);
        d.key(Qt::Key_A, Qt::ControlModifier); d.type(QStringLiteral("x")); d.key(Qt::Key_Return); QCOMPARE(d.model->player.timeline()->timecodeStart, 3610.0);
        d.open("TimecodeWindow"); QVERIFY(d.says(QStringLiteral("01:00:10:00 to 01:00:30:00"))); QVERIFY(d.says(QStringLiteral("Sample")));
        QVERIFY(d.click(QStringLiteral("Read from"))); d.fade(); QVERIFY(d.click(QStringLiteral("MIDI timecode"))); d.fade(); QVERIFY(d.has(QStringLiteral("Turn on MIDI"))); QVERIFY(!d.has(QStringLiteral("Frames per second")));
        QCOMPARE(d.warnings, QStringList());
    }
    void aClickChoosesACueAndTheKeysGoOn()
    {
        Desk d; fill(d, d.sample()); auto &p = d.model->player; d.open("TimelineWindow", {1000, 700}); const auto count = [&] { return p.timeline()->cues.size(); };
        const auto cue = [](int i) { return QStringLiteral("0:%1.00, Show “Sample”, slide %2").arg(i * 5, 2, 10, QLatin1Char('0')).arg(i + 1); };
        // In the list: nothing opens, the arrows go on from there.
        const auto inList = [&](int i) { auto *r = d.named(cue(i)).last(); return r->mapToScene(QPointF(r->width() / 2, r->height() / 2)); };
        d.click(inList(0)); QVERIFY(!d.has(QStringLiteral("Search"))); QVERIFY(d.has(QStringLiteral("Delete"))); d.key(Qt::Key_Down); d.key(Qt::Key_Down, Qt::ShiftModifier); QVERIFY(d.says(QStringLiteral("2 of 3 chosen")));
        d.key(Qt::Key_Delete); QCOMPARE(count(), 1); QCOMPARE(d.c()->ui()->notices()->current().value(QStringLiteral("text")).toString(), QStringLiteral("Deleted 2 cues.")); d.key(Qt::Key_Z, Qt::ControlModifier); QCOMPARE(count(), 3); QVERIFY(d.c()->ui()->notices()->current().isEmpty());
        d.key(Qt::Key_A, Qt::ControlModifier); QVERIFY(d.says(QStringLiteral("3 of 3 chosen"))); d.key(Qt::Key_Escape); QVERIFY(d.says(QStringLiteral("3 cues")));
        // On the strip the same.
        d.click(d.centre(d.named(cue(1)).first())); d.key(Qt::Key_Delete); QCOMPARE(count(), 2); QVERIFY(!p.timeline()->cue(QUuid()) && p.timeline()->cues[1].time == 10); d.key(Qt::Key_Z, Qt::ControlModifier); QCOMPARE(count(), 3);
        d.click(d.centre(d.named(cue(0)).first())); d.click(d.centre(d.named(cue(2)).first()), Qt::LeftButton, Qt::ShiftModifier); QVERIFY(d.says(QStringLiteral("3 of 3 chosen")));
        // The empty lane takes the choice away.
        d.click(d.centre(d.named(cue(0)).first()) + QPointF(0, 44)); QVERIFY(d.says(QStringLiteral("3 cues")));
        // A double click and Return open what the cue does.
        d.click(inList(1)); d.key(Qt::Key_Return); d.fade(); QVERIFY(d.has(QStringLiteral("Search"))); d.type(QStringLiteral("clear everything")); d.key(Qt::Key_Return); d.fade(); QCOMPARE(p.timeline()->cues[1].command, Command::clearAll()); QVERIFY(!d.has(QStringLiteral("Search")));
        d.key(Qt::Key_Z, Qt::ControlModifier); QVERIFY(p.timeline()->cues[1].isSlide()); QCOMPARE(d.warnings, QStringList());
    }
    void theStripZoomsFollowsAndGoesPastTheEnd()
    {
        Desk d; auto *doc = d.sample(); auto &p = d.model->player; double now = 1000; p.usesTimer = false; p.now = [&] { return now; }; p.open(doc->path());
        p.edit(QStringLiteral("Fill"), [](Timeline &t) { for (const double at : {0.0, 60.0, 118.0}) { TimelineCue c; c.time = at; c.command = Command::previousSlide(); t.cues.append(c); } });
        d.open("TimelineWindow", {1000, 700}); auto *ruler = d.find(QStringLiteral("Time ruler")); auto *track = ruler->parentItem()->parentItem(); const double fits = track->property("contentWidth").toDouble(), width = track->width();
        // The end of the last cue is at 120 s; the pointer goes on past it.
        d.click(ruler->mapToScene(QPointF(width * 125 / p.span(), 12))); QVERIFY2(std::abs(p.position() - 125) < 1, qPrintable(QString::number(p.position()))); QVERIFY(d.says(QStringLiteral("Add cue at 2:0")));
        for (int i = 0; i < 4; ++i) d.key(Qt::Key_Equal, Qt::ControlModifier);
        const double wide = track->property("contentWidth").toDouble(), from = track->property("contentX").toDouble(); QVERIFY(wide > fits * 6); QVERIFY2(std::abs((from + width / 2) / wide - 0.5) < 0.02, qPrintable(QString::number((from + width / 2) / wide)));
        p.seek(0); d.settle(); QCOMPARE(track->property("contentX").toDouble(), 0.0);
        p.play(); for (int i = 0; i < 60 && p.position() < 24; ++i) { now += 0.5; p.tick(); } d.settle(); const double x = p.position() * wide / p.span(), left = track->property("contentX").toDouble(); QVERIFY2(left > 0 && left < x && left + width > x, qPrintable(QString::number(left))); p.pause();
        for (int i = 0; i < 4; ++i) d.key(Qt::Key_Minus, Qt::ControlModifier);
        QVERIFY(track->property("contentWidth").toDouble() <= fits + 1);
        QCOMPARE(d.warnings, QStringList()); p.now = &steadySeconds;
    }
    void keysBelongToTheWindowInFront()
    {
        Desk d; fill(d, d.sample()); d.open("TimelineWindow"); int others = 0;
        d.c()->ui()->addMenu(QStringLiteral("Edit"), QStringLiteral("Undo"), KeyShortcut::parse(QStringLiteral("Ctrl+Z")), [&] { ++others; });
        d.model->player.edit(QStringLiteral("Loop"), [](Timeline &t) { t.loops = true; });
        d.key(Qt::Key_Z, Qt::ControlModifier); QVERIFY(!d.model->player.timeline()->loops); QCOMPARE(others, 0);
        WindowUndo::front = [] { return nullptr; }; d.key(Qt::Key_Z, Qt::ControlModifier); QCOMPARE(others, 1);
    }
};
AMVON_TEST(TimelinePageTests)
#include "PageTests.moc"
