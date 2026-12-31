#include "Automation/Calendar/Schedule.h"
#include "Core/EditedList.h"
#include "Core/Undo.h"
#include "Stage.h"

using namespace amvon;

class ScheduleTests : public QObject {
    Q_OBJECT
    using W = ScheduledEvent::When;
    const QTimeZone zone{"America/New_York"};
    static const std::set<int> &every() { static const std::set<int> d{1, 2, 3, 4, 5, 6, 7}; return d; }
    double date(int y, int mo, int d, int h, int mi = 0, int s = 0) const { return double(QDateTime(QDate(y, mo, d), QTime(h, mi, s), zone).toMSecsSinceEpoch()) / 1000; }
    static ScheduledEvent event(const W &w, double since) { ScheduledEvent e; e.when = w; e.command = Command::nextSlide(); e.since.seconds = since; return e; }
private slots:
    void initTestCase() { QVERIFY(zone.isValid()); }
    void weeklyFindsTheNearestDay()
    {
        const auto e = event(W::weekly({1, 4}, 10, 30), 0); // Sunday and Wednesday
        QCOMPARE(e.next(date(2026, 6, 1, 12), zone).value(), date(2026, 6, 3, 10, 30)); QCOMPARE(e.next(date(2026, 6, 3, 10, 30), zone).value(), date(2026, 6, 7, 10, 30)); QVERIFY(!event(W::weekly({}, 1, 0), 0).next(date(2026, 6, 1, 12), zone));
        QCOMPARE(event(W::weekly({2}, 0, 0), 0).next(date(2026, 6, 1, 0), zone).value(), date(2026, 6, 8, 0)); // a whole week on
    }
    void keepsClockTimeWhenClocksChange()
    {
        const auto e = event(W::weekly(every(), 10, 0), 0);
        QCOMPARE(e.next(date(2026, 3, 7, 11), zone).value(), date(2026, 3, 8, 10)); QCOMPARE(date(2026, 3, 8, 10) - date(2026, 3, 7, 10), 23 * 3600.0);
        QCOMPARE(e.next(date(2026, 10, 31, 11), zone).value(), date(2026, 11, 1, 10)); QCOMPARE(date(2026, 11, 1, 10) - date(2026, 10, 31, 10), 25 * 3600.0);
    }
    void skippedHourRunsOnceAndRepeatedHourRunsOnce()
    {
        const auto e = event(W::weekly(every(), 2, 30), 0); QCOMPARE(e.next(date(2026, 3, 8, 0), zone).value(), date(2026, 3, 8, 3)); QCOMPARE(e.next(date(2026, 3, 8, 3), zone).value(), date(2026, 3, 9, 2, 30));
        const auto twice = event(W::weekly(every(), 1, 30), 0); const double first = twice.next(date(2026, 11, 1, 0), zone).value(); QCOMPARE(first, date(2026, 11, 1, 0) + 5400); QCOMPARE(twice.next(first, zone).value(), date(2026, 11, 2, 1, 30));
    }
    void lateEventRunsOnceWithinTheLimit()
    {
        auto e = event(W::weekly(every(), 10, 0), date(2026, 6, 1, 0)); QCOMPARE(e.due(date(2026, 6, 20, 10, 4), 300, zone).value(), date(2026, 6, 20, 10)); QVERIFY(!e.due(date(2026, 6, 20, 10, 6), 300, zone));
        QCOMPARE(e.due(date(2026, 6, 20, 12), 5 * 86400, zone).value(), date(2026, 6, 20, 10)); // five missed days, one run
        e.lastRun = WallTime{date(2026, 6, 20, 10, 4)}; QVERIFY(!e.due(date(2026, 6, 20, 10, 4, 30), 300, zone)); QVERIFY(e.due(date(2026, 6, 21, 10), 300, zone)); e.isOn = false; QVERIFY(!e.due(date(2026, 6, 21, 10), 300, zone));
        QVERIFY(!event(W::at({date(2026, 6, 1, 9)}), date(2026, 6, 1, 9, 1)).due(date(2026, 6, 1, 9, 2), 300, zone)); // made after its time
    }
    void hasTheFormOfTheMac()
    {
        ScheduledEvent e; e.name = "Doors"; e.when = W::weekly({4, 1}, 9, 45, 30); e.command = Command::clearAll(); e.since.seconds = WallTime::beginning + 100;
        const QJsonObject o{{"id", text(e.id)}, {"name", "Doors"}, {"isOn", true}, {"when", QJsonObject{{"weekly", QJsonObject{{"days", QJsonArray{1, 4}}, {"hour", 9}, {"minute", 45}, {"second", 30}}}}}, {"command", QJsonObject{{"clearAll", QJsonObject()}}}, {"since", 100.0}};
        QCOMPARE(json::write(e).toObject(), o); ScheduledEvent back; QVERIFY(json::read(QJsonValue(o), back)); QCOMPARE(back, e);
        W once; QVERIFY(once.fromJson(QJsonObject{{"once", QJsonObject{{"_0", 1.5}}}})); QCOMPARE(once.once.seconds, WallTime::beginning + 1.5); QCOMPARE(once.toJson(), QJsonValue(QJsonObject{{"once", QJsonObject{{"_0", 1.5}}}})); QVERIFY(!once.fromJson(QJsonObject{{"never", QJsonObject()}}));
    }
    void schedulerRunsMarksAndGoesOn()
    {
        Stage c; Scheduler s(*c.workspace, 300); QList<Command> ran; s.run = [&](const Command &x) { ran.append(x); return true; }; s.title = [](const Command &) { return QStringLiteral("Something"); };
        const double now = wallSeconds(); auto late = event(W::at({now - 60}), now - 600), tooLate = event(W::at({now - 400}), now - 600); late.command = Command::clearAll(); tooLate.command = Command::record(true); const auto soon = event(W::at({now + 0.4}), now);
        s.store.set({late, tooLate, soon}); QVERIFY(until([&] { return ran.size() == 2; })); QCOMPARE(ran, (QList{Command::clearAll(), Command::nextSlide()})); QVERIFY2(std::abs(wallSeconds() - now - 0.4) < 0.1, qPrintable(QString::number(wallSeconds() - now)));
        s.check(); s.check(); QCOMPARE(ran.size(), 2); QCOMPARE(s.log().size(), 2); QCOMPARE(s.log()[1].text, "Something, late"); QCOMPARE(s.log()[0].text, "Something"); QVERIFY(!s.store.items()[0].isOn); QVERIFY(!s.next());
    }
    void sleepAndClockChangesAreMadeUpFor()
    {
        Stage c; double now = date(2026, 6, 1, 9); Scheduler s(*c.workspace, 300); s.now = [&] { return now; }; s.zone = [this] { return zone; }; int ran = 0; bool works = true; s.run = [&](const Command &) { ++ran; return works; };
        auto e = event(W::weekly(every(), 10, 0), now); e.name = "Welcome"; s.store.set({e}); s.check(); QCOMPARE(s.next().value(), date(2026, 6, 1, 10)); const auto up = s.upcoming(3, now); QCOMPARE(up.size(), 3); QCOMPARE(up[2].time, date(2026, 6, 3, 10));
        now = date(2026, 6, 1, 10, 3); s.check(); QCOMPARE(ran, 1); QCOMPARE(s.log()[0].text, "Welcome, late"); QCOMPARE(s.next().value(), date(2026, 6, 2, 10)); now = date(2026, 6, 1, 9); s.check(); now = date(2026, 6, 1, 10); s.check(); QCOMPARE(ran, 1); // the clock was set back: the same hour does not run twice
        now = date(2026, 6, 4, 23); s.check(); QCOMPARE(ran, 1); works = false; now = date(2026, 6, 5, 10); s.check(); QCOMPARE(s.log()[0].text, "Welcome: could not run"); QVERIFY(!s.log()[0].ok);
        Scheduler again(*c.workspace, 300); QCOMPARE(again.store.items()[0].lastRun->seconds, now); // on disk before it ran
    }
    void undoNeverRunsAnEventTwiceOrLate()
    {
        Stage c; double now = date(2026, 6, 1, 9); const double start = now; Scheduler s(*c.workspace, 300); s.now = [&] { return now; }; s.zone = [this] { return zone; }; UndoHub hub; EditedList<ScheduledEvent> events(s.store, "event", hub); int ran = 0; s.run = [&](const Command &) { ++ran; return true; };
        const auto at = [&](double t) { now = start + t; s.check(); }; const auto made = [&](const QString &name, double t, bool acts = true) { auto e = event(W::at({start + t}), now); e.name = name; if (!acts) e.command.reset(); return events.add(e); };
        const auto id = made("Start", 60); at(0); events.rename(id, "Begin"); at(61); QCOMPARE(ran, 1); QVERIFY(!s.store.items()[0].isOn);
        hub.undoLists(); QCOMPARE(s.store.items()[0].name, "Start"); at(62); QCOMPARE(ran, 1); QVERIFY(s.store.items()[0].lastRun); // it ran already
        // Deleted before its time, brought back after it.
        const auto other = made("Later", 120); at(70); events.remove(other); at(71); hub.undoLists(); at(130); QCOMPARE(ran, 1); QCOMPARE(s.store.items().size(), 2);
        // The same for one without an action, and for one that was off.
        const auto third = made("Third", 200, false); at(140); events.change(third, [](auto &e) { e.command = Command::clearAll(); }); at(210); QCOMPARE(ran, 1);
        events.change(third, [&](auto &e) { e.when = W::at({start + 230}); }); at(220); at(231); QCOMPARE(ran, 2); // moved ahead, it runs
        const auto fourth = made("Fourth", 300); events.change(fourth, [](auto &e) { e.isOn = false; }); at(290); at(310); events.change(fourth, [](auto &e) { e.isOn = true; }); at(311); QCOMPARE(ran, 2);
    }
};
AMVON_TEST(ScheduleTests)
#include "ScheduleTests.moc"
