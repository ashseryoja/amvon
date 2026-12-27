#include "Bench.h"
#include <cmath>

using namespace amvon;
using Phase = TimerRun::Phase;

class TimerTests : public QObject {
    Q_OBJECT
private slots:
    void countsDownPausesAndResumes()
    {
        Bench b; const auto id = b.add(Kind::countdown(300));
        QCOMPARE(b.text(id), "5:00");
        QVERIFY(b.run(start(id))); QCOMPARE(b.text(id), "5:00");
        b.pass(0.4); QCOMPARE(b.text(id), "5:00");
        b.pass(0.6); QCOMPARE(b.text(id), "4:59");
        b.pass(59); QCOMPARE(b.text(id), "4:00");
        b.run(stop(id)); b.pass(500); QCOMPARE(b.text(id), "4:00");
        b.run(start(id)); b.pass(30); QCOMPARE(b.text(id), "3:30");
        b.run(reset(id)); QCOMPARE(b.text(id), "5:00"); QCOMPARE(b.phase(id), Phase::Idle);
    }
    void startTwiceDoesNotRestart()
    {
        Bench b; const auto id = b.add(Kind::countdown(60));
        b.run(start(id)); b.pass(10); b.run(start(id)); b.pass(10); QCOMPARE(b.text(id), "0:40");
    }
    void stopsAtZeroAndStartsOver()
    {
        Bench b; const auto id = b.add(Kind::countdown(10));
        b.run(start(id)); b.pass(10); QCOMPARE(b.text(id), "0:00"); QCOMPARE(b.phase(id), Phase::Finished);
        b.pass(100); QCOMPARE(b.text(id), "0:00");
        b.run(start(id)); b.pass(1); QCOMPARE(b.text(id), "0:09");
    }
    void overrunGoesBelowZero()
    {
        Bench b; const auto id = b.add(Kind::countdown(10), true);
        b.run(start(id)); b.pass(10); QCOMPARE(b.text(id), "0:00");
        b.pass(0.9); QCOMPARE(b.text(id), "0:00"); b.pass(0.1); QCOMPARE(b.text(id), "-0:01"); b.pass(3661); QCOMPARE(b.text(id), "-1:01:02");
        QCOMPARE(b.color(id), timerOverrun);
    }
    void neverDriftsOverManySmallSteps()
    {
        Bench b; const auto id = b.add(Kind::elapsed(0));
        b.run(start(id));
        for (int i = 0; i < 36000; ++i) b.clock->pass(0.1); // an hour of late, uneven looks at the clock
        b.engine().update(); QCOMPARE(b.text(id), "1:00:00");
    }
    void sleepCountsAndChangesOfTheClockDoNot()
    {
        Bench b; const auto down = b.add(Kind::countdown(3600)), until = b.add(Kind::until(12 * 3600));
        b.run(start(down)); b.run(start(until)); QCOMPARE(b.text(until), "2:00:00");
        b.pass(1800); QCOMPARE(b.text(down), "30:00"); QCOMPARE(b.text(until), "1:30:00"); // one jump, as after sleep
        b.clock->wall += 600; b.engine().update(); // the clock was set ten minutes ahead
        QCOMPARE(b.text(down), "30:00"); QCOMPARE(b.text(until), "1:20:00");
    }
    void elapsedStopsAtItsEndOrRunsOn()
    {
        Bench b; const auto a = b.add(Kind::elapsed(60, 90)), c = b.add(Kind::elapsed(0, 30), true);
        b.tools->startAll(); b.pass(29.9); QCOMPARE(b.text(a), "1:29"); QCOMPARE(b.phase(a), Phase::Running);
        b.pass(0.1); QCOMPARE(b.text(a), "1:30"); QCOMPARE(b.phase(a), Phase::Finished);
        b.pass(10); QCOMPARE(b.text(a), "1:30"); QCOMPARE(b.text(c), "0:40"); QCOMPARE(b.color(c), timerOverrun);
    }
    void severalRunIndependently()
    {
        Bench b; const auto x = b.add(Kind::countdown(60)), y = b.add(Kind::elapsed(0));
        b.run(start(x)); b.pass(10); b.run(start(y)); b.pass(5);
        QCOMPARE(b.text(x), "0:45"); QCOMPARE(b.text(y), "0:05");
        b.tools->stopAll(); b.pass(5); QCOMPARE(b.text(x), "0:45"); b.tools->resetAll(); QCOMPARE(b.text(x), "1:00"); QCOMPARE(b.text(y), "0:00");
    }

    // Time of day
    void crossesMidnight()
    {
        Bench b(FakeClock("2026-03-10T23:59:30")); const auto id = b.add(Kind::until(600));
        QCOMPARE(b.text(id), ""); b.run(start(id)); QCOMPARE(b.text(id), "10:30");
        b.pass(60); QCOMPARE(b.text(id), "9:30"); b.pass(570); QCOMPARE(b.text(id), "0:00"); QCOMPARE(b.phase(id), Phase::Finished);
    }
    void midnightItselfAndTwentyFour()
    {
        for (const double s : {0.0, 86400.0}) {
            Bench b(FakeClock("2026-03-10T23:00:00")); const auto id = b.add(Kind::until(s));
            b.run(start(id)); QCOMPARE(b.text(id), "1:00:00");
        }
    }
    void passedTimeMeansTomorrowUnlessItRunsOn()
    {
        Bench b(FakeClock("2026-03-10T10:02:00"));
        const auto tomorrow = b.add(Kind::until(10 * 3600)), late = b.add(Kind::until(10 * 3600), true), night = b.add(Kind::until(2 * 3600), true);
        b.tools->startAll();
        QCOMPARE(b.text(tomorrow), "23:58:00"); QCOMPARE(b.text(late), "-2:00"); QCOMPARE(b.text(night), "15:58:00");
    }
    void daysWithAChangeOfTheClock()
    {
        // New York goes from 2:00 to 3:00 on 8 March 2026 and from 2:00 back to 1:00 on 1 November.
        Bench spring(FakeClock("2026-03-08T00:00:00", "America/New_York")); const auto a = spring.add(Kind::until(10 * 3600));
        spring.run(start(a)); QCOMPARE(spring.text(a), "9:00:00");
        Bench autumn(FakeClock("2026-11-01T00:00:00", "America/New_York")); const auto c = autumn.add(Kind::until(10 * 3600));
        autumn.run(start(c)); QCOMPARE(autumn.text(c), "11:00:00");
        // 2:30 does not exist that night: the first moment after the gap counts.
        const QTimeZone ny("America/New_York");
        const double from = double(QDateTime(QDate(2026, 3, 8), QTime(0, 0), ny).toSecsSinceEpoch());
        QCOMPARE(nextTimeOfDay(2 * 3600 + 1800, from, ny) - from, 2 * 3600.0);
        QCOMPARE(nextTimeOfDay(0, from, ny), from); QCOMPARE(nextTimeOfDay(0, from + 1, ny) - from, 23 * 3600.0);
        QCOMPARE(from - lastTimeOfDay(23 * 3600, from, ny), 3600.0);
    }
    void aPausedTimeOfDayKeepsItsText()
    {
        Bench b; const auto id = b.add(Kind::until(11 * 3600));
        b.run(start(id)); b.pass(600); b.run(stop(id)); b.pass(600); QCOMPARE(b.text(id), "50:00");
        b.run(start(id)); QCOMPARE(b.text(id), "40:00"); // the hour did not wait
    }

    // Changes while running
    void addsAndTakesTime()
    {
        Bench b; const auto id = b.add(Kind::countdown(60));
        b.run(start(id)); b.pass(30); b.engine().adjust(id, 60); QCOMPARE(b.text(id), "1:30"); b.engine().adjust(id, -60); QCOMPARE(b.text(id), "0:30");
        b.pass(30); QCOMPARE(b.phase(id), Phase::Finished); b.engine().adjust(id, 60); QCOMPARE(b.text(id), "1:00"); b.pass(10); QCOMPARE(b.text(id), "0:50");
        b.run(reset(id)); QCOMPARE(b.text(id), "1:00"); b.engine().adjust(id, -300); QCOMPARE(b.text(id), "0:00"); b.engine().adjust(id, 60); QCOMPARE(b.text(id), "1:00");
        const auto u = b.add(Kind::until(10 * 3600 + 300)); // the clock says 10:01:10
        b.run(start(u)); b.engine().adjust(u, 60); QCOMPARE(b.text(u), "4:50"); b.pass(290); QCOMPARE(b.text(u), "0:00"); b.engine().adjust(u, 60); b.pass(5); QCOMPARE(b.text(u), "0:55");
    }
    void followsEditedSettings()
    {
        Bench b; const auto id = b.add(Kind::countdown(60));
        auto kind = [&](const Kind &k) { b.ws().timers.editItem(id, [&](TimerSpec &t) { t.kind = k; }); b.engine().update(); };
        b.run(start(id)); b.pass(10);
        kind(Kind::countdown(120)); QCOMPARE(b.text(id), "1:50"); QCOMPARE(b.phase(id), Phase::Running);
        kind(Kind::elapsed(0)); QCOMPARE(b.phase(id), Phase::Idle); QCOMPARE(b.text(id), "0:00");
        b.ws().timers.set({}); b.engine().update(); QVERIFY(b.live().timerText().isEmpty()); QVERIFY(b.engine().runs().isEmpty()); QVERIFY(!b.run(start(id)));
    }
    void publishesOnlyWhenTheTextChanges()
    {
        Bench b; const auto id = b.add(Kind::countdown(60));
        b.run(start(id));
        int texts = 0;
        QString last = b.text(id);
        QObject::connect(&b.live(), &LiveState::timersTicked, [&] { if (b.text(id) != last) { last = b.text(id); ++texts; } });
        QSignalSpy ticks(&b.live(), &LiveState::timersTicked);
        for (int i = 0; i < 30; ++i) b.pass(0.1);
        QCOMPARE(texts, 3);
        QCOMPARE(ticks.size(), 6); // the seconds and the text
    }

    // Look
    void coloursNearTheEnd()
    {
        Bench b; const auto id = b.add(Kind::countdown(120), true); const ProColor red(1, 0, 0), white = ProColor::white();
        TimerStyle s;
        s.warnings = {{60, white}, {10, red}};
        b.tools->settings->setStyle(s, id);
        b.run(start(id)); QVERIFY(!b.color(id));
        b.pass(59.9); QVERIFY(!b.color(id)); b.pass(0.1); QCOMPARE(b.color(id), white); b.pass(50); QCOMPARE(b.color(id), red); b.pass(10); QCOMPARE(b.color(id), red);
        b.pass(1); QCOMPARE(b.color(id), timerOverrun); b.run(reset(id)); QVERIFY(!b.color(id));
    }
    void formats()
    {
        auto t = [](double v, TimerFormat f, bool down = false) { return timing::text(v, f, down); };
        using F = TimerFormat;
        QCOMPARE(t(3905, F::Automatic), "1:05:05"); QCOMPARE(t(65, F::Automatic), "1:05"); QCOMPARE(t(65, F::Hours), "0:01:05"); QCOMPARE(t(3905, F::Minutes), "65:05"); QCOMPARE(t(5, F::Minutes), "00:05");
        QCOMPARE(t(3905, F::Seconds), "3905"); QCOMPARE(t(3905, F::HoursMinutes), "1:05"); QCOMPARE(t(65.27, F::Tenths), "1:05.2"); QCOMPARE(t(65.27, F::Tenths, true), "1:05.3");
        QCOMPARE(t(0.2, F::Automatic, true), "0:01"); QCOMPARE(t(-0.2, F::Automatic, true), "0:00"); QCOMPARE(t(-1.5, F::Automatic, true), "-0:01");
    }
    void wakesExactlyWhenSomethingChanges()
    {
        const TimerStyle s;
        auto near = [](double a, double b) { return std::abs(a - b) < 0.002; };
        QVERIFY(near(timing::untilChange(299.6, 299.6, s, true), 0.6)); QVERIFY(near(timing::untilChange(300, 300, s, true), 1));
        QVERIFY(near(timing::untilChange(4.25, {}, s, false), 0.75)); QVERIFY(near(timing::untilChange(-0.3, -0.3, s, true), 0.7));
        TimerStyle m;
        m.format = TimerFormat::HoursMinutes; // the colour changes in the middle of a shown minute
        m.warnings = {{90, ProColor::white()}};
        QVERIFY(near(timing::untilChange(100, 100, m, true), 10));
    }
    void readsTypedLengths()
    {
        const std::pair<const char *, double> good[] = {{"5", 300}, {"5:00", 300}, {"1:30:00", 5400}, {"90s", 90}, {"1h 30m", 5400}, {"1.5m", 90}, {"0:30", 30}, {" 2m ", 120}};
        for (const auto &[s, v] : good) QVERIFY2(lengths::parse(s) == v, s);
        for (const char *s : {"", "abc", "1:2:3:4", "5x", "-5", "1:-2", "h", "999999999"}) QVERIFY2(!lengths::parse(s), s);
        QCOMPARE(lengths::text(300), "5:00"); QCOMPARE(lengths::text(5400), "1:30:00"); QCOMPARE(lengths::text(5), "0:05");
    }
    void readsTimesOfDay()
    {
        const std::pair<const char *, double> good[] = {{"10:00", 36000}, {"10:00:30", 36030}, {"7:30 pm", 70200}, {"19", 68400}, {"24:00", 0}, {"12am", 0}, {"12:15 p.m.", 44100}};
        for (const auto &[s, v] : good) QVERIFY2(timeOfDay::parse(s) == v, s);
        for (const char *s : {"", "25", "10:60", "13 pm", "a", "10:00:00:00", "24:01", "-1"}) QVERIFY2(!timeOfDay::parse(s), s);
        QCOMPARE(timeOfDay::text(36000), "10:00"); QCOMPARE(timeOfDay::text(36030), "10:00:30");
    }

    /// With the real clock: on the second, and nothing runs while no timer does.
    void ticksOnTheSecondAndSleepsOtherwise()
    {
        QTemporaryDir folder;
        Workspace ws(folder.path());
        AppContext context(&ws);
        LiveTools tools(&context);
        QTRY_VERIFY(tools.engine->isAsleep());
        const auto id = tools.addTimer(); // five minutes
        QTest::qWait(20);
        QVERIFY(tools.engine->isAsleep());
        const double from = steadySeconds();
        context.commands()->run(start(id));
        QVERIFY(!tools.engine->isAsleep());
        QTRY_COMPARE_WITH_TIMEOUT(context.live()->timerText().value(id), "4:59", 1500);
        const double first = steadySeconds() - from;
        QVERIFY2(first >= 0.999 && first < 1.1, qPrintable(QString::number(first)));
        context.commands()->run(stop(id));
        QTRY_VERIFY(tools.engine->isAsleep());
    }
};
AMVON_TEST(TimerTests)
#include "TimerTests.moc"
