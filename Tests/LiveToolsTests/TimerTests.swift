import Foundation
import Testing
import ProFormat
@testable import Core
@testable import LiveTools

@MainActor @Suite struct Timers {
    @Test func countsDownPausesAndResumes() {
        let b = Bench(), id = b.add(.countdown(seconds: 300))
        #expect(b.text(id) == "5:00")
        #expect(b.run(.timer(id, .start))); #expect(b.text(id) == "5:00")
        b.pass(0.4); #expect(b.text(id) == "5:00")
        b.pass(0.6); #expect(b.text(id) == "4:59")
        b.pass(59); #expect(b.text(id) == "4:00")
        _ = b.run(.timer(id, .stop)); b.pass(500); #expect(b.text(id) == "4:00")
        _ = b.run(.timer(id, .start)); b.pass(30); #expect(b.text(id) == "3:30")
        _ = b.run(.timer(id, .reset)); #expect(b.text(id) == "5:00"); #expect(b.engine.run(id).phase == .idle)
    }
    @Test func startTwiceDoesNotRestart() {
        let b = Bench(), id = b.add(.countdown(seconds: 60))
        _ = b.run(.timer(id, .start)); b.pass(10); _ = b.run(.timer(id, .start)); b.pass(10); #expect(b.text(id) == "0:40")
    }
    @Test func stopsAtZeroAndStartsOver() {
        let b = Bench(), id = b.add(.countdown(seconds: 10))
        _ = b.run(.timer(id, .start)); b.pass(10); #expect(b.text(id) == "0:00"); #expect(b.engine.run(id).phase == .finished)
        b.pass(100); #expect(b.text(id) == "0:00")
        _ = b.run(.timer(id, .start)); b.pass(1); #expect(b.text(id) == "0:09")
    }
    @Test func overrunGoesBelowZero() {
        let b = Bench(), id = b.add(.countdown(seconds: 10), overrun: true)
        _ = b.run(.timer(id, .start)); b.pass(10); #expect(b.text(id) == "0:00")
        b.pass(0.9); #expect(b.text(id) == "0:00"); b.pass(0.1); #expect(b.text(id) == "-0:01"); b.pass(3661); #expect(b.text(id) == "-1:01:02")
        #expect(b.live.timerColor[id] == .timerOverrun)
    }
    @Test func neverDriftsOverManySmallSteps() {
        let b = Bench(), id = b.add(.elapsed(from: 0, to: nil))
        _ = b.run(.timer(id, .start))
        for _ in 0..<36_000 { b.clock.pass(0.1) } // an hour of late, uneven looks at the clock
        b.engine.update(); #expect(b.text(id) == "1:00:00")
    }
    @Test func sleepCountsAndWallClockChangesDoNot() {
        let b = Bench(), down = b.add(.countdown(seconds: 3600)), until = b.add(.until(secondsFromMidnight: 12 * 3600))
        _ = b.run(.timer(down, .start)); _ = b.run(.timer(until, .start)); #expect(b.text(until) == "2:00:00")
        b.pass(1800); #expect(b.text(down) == "30:00"); #expect(b.text(until) == "1:30:00") // one jump, as after sleep
        b.clock.now += 600; b.engine.update() // the clock was set ten minutes ahead
        #expect(b.text(down) == "30:00"); #expect(b.text(until) == "1:20:00")
    }
    @Test func elapsedStopsAtItsEndOrRunsOn() {
        let b = Bench(), a = b.add(.elapsed(from: 60, to: 90)), c = b.add(.elapsed(from: 0, to: 30), overrun: true)
        b.engine.allTimers(.start); b.pass(29.9); #expect(b.text(a) == "1:29"); #expect(b.engine.run(a).phase == .running)
        b.pass(0.1); #expect(b.text(a) == "1:30"); #expect(b.engine.run(a).phase == .finished)
        b.pass(10); #expect(b.text(a) == "1:30"); #expect(b.text(c) == "0:40"); #expect(b.live.timerColor[c] == .timerOverrun)
    }
    @Test func severalRunIndependently() {
        let b = Bench(), x = b.add(.countdown(seconds: 60)), y = b.add(.elapsed(from: 0, to: nil))
        _ = b.run(.timer(x, .start)); b.pass(10); _ = b.run(.timer(y, .start)); b.pass(5)
        #expect(b.text(x) == "0:45"); #expect(b.text(y) == "0:05")
        b.engine.allTimers(.stop); b.pass(5); #expect(b.text(x) == "0:45"); b.engine.allTimers(.reset); #expect(b.text(x) == "1:00"); #expect(b.text(y) == "0:00")
    }

    // MARK: Time of day
    @Test func crossesMidnight() {
        let b = Bench(FakeClock("2026-03-10T23:59:30")), id = b.add(.until(secondsFromMidnight: 600))
        #expect(b.text(id) == ""); _ = b.run(.timer(id, .start)); #expect(b.text(id) == "10:30")
        b.pass(60); #expect(b.text(id) == "9:30"); b.pass(570); #expect(b.text(id) == "0:00"); #expect(b.engine.run(id).phase == .finished)
    }
    @Test func midnightItselfAndTwentyFour() {
        for s in [0.0, 86400] {
            let b = Bench(FakeClock("2026-03-10T23:00:00")), id = b.add(.until(secondsFromMidnight: s))
            _ = b.run(.timer(id, .start)); #expect(b.text(id) == "1:00:00")
        }
    }
    @Test func passedTimeMeansTomorrowUnlessOverrun() {
        let clock = FakeClock("2026-03-10T10:02:00")
        let b = Bench(clock), tomorrow = b.add(.until(secondsFromMidnight: 10 * 3600)), late = b.add(.until(secondsFromMidnight: 10 * 3600), overrun: true), evening = b.add(.until(secondsFromMidnight: 2 * 3600), overrun: true)
        b.engine.allTimers(.start)
        #expect(b.text(tomorrow) == "23:58:00"); #expect(b.text(late) == "-2:00"); #expect(b.text(evening) == "15:58:00")
    }
    @Test func springForwardLosesAnHour() {
        // New York moves from 2:00 to 3:00 on 8 March 2026.
        let b = Bench(FakeClock("2026-03-08T00:00:00", zone: "America/New_York")), id = b.add(.until(secondsFromMidnight: 10 * 3600))
        _ = b.run(.timer(id, .start)); #expect(b.text(id) == "9:00:00")
    }
    @Test func pausedTimeOfDayKeepsItsText() {
        let b = Bench(), id = b.add(.until(secondsFromMidnight: 11 * 3600))
        _ = b.run(.timer(id, .start)); b.pass(600); _ = b.run(.timer(id, .stop)); b.pass(600); #expect(b.text(id) == "50:00")
        _ = b.run(.timer(id, .start)); #expect(b.text(id) == "40:00") // the hour did not wait
    }

    // MARK: Changes while running
    @Test func addsAndTakesTime() {
        let b = Bench(), id = b.add(.countdown(seconds: 60))
        _ = b.run(.timer(id, .start)); b.pass(30); b.engine.adjust(id, by: 60); #expect(b.text(id) == "1:30"); b.engine.adjust(id, by: -60); #expect(b.text(id) == "0:30")
        b.pass(30); #expect(b.engine.run(id).phase == .finished); b.engine.adjust(id, by: 60); #expect(b.text(id) == "1:00"); b.pass(10); #expect(b.text(id) == "0:50")
        _ = b.run(.timer(id, .reset)); #expect(b.text(id) == "1:00"); b.engine.adjust(id, by: -300); #expect(b.text(id) == "0:00"); b.engine.adjust(id, by: 60); #expect(b.text(id) == "1:00")
        let u = b.add(.until(secondsFromMidnight: 10 * 3600 + 300)) // the clock says 10:01:10
        _ = b.run(.timer(u, .start)); b.engine.adjust(u, by: 60); #expect(b.text(u) == "4:50"); b.pass(290); #expect(b.text(u) == "0:00"); b.engine.adjust(u, by: 60); b.pass(5); #expect(b.text(u) == "0:55")
    }
    @Test func followsEditedSettings() {
        let b = Bench(), id = b.add(.countdown(seconds: 60))
        _ = b.run(.timer(id, .start)); b.pass(10)
        b.ws.timers.items[0].kind = .countdown(seconds: 120); b.engine.update(); #expect(b.text(id) == "1:50"); #expect(b.engine.run(id).phase == .running)
        b.ws.timers.items[0].kind = .elapsed(from: 0, to: nil); b.engine.update(); #expect(b.engine.run(id).phase == .idle); #expect(b.text(id) == "0:00")
        b.ws.timers.items = []; b.engine.update(); #expect(b.live.timerText.isEmpty); #expect(b.engine.runs.isEmpty); #expect(!b.run(.timer(id, .start)))
    }
    @Test func publishesOnlyWhenTheTextChanges() {
        let b = Bench(), id = b.add(.countdown(seconds: 60))
        _ = b.run(.timer(id, .start))
        var texts = 0; let watch = b.live.$timerText.dropFirst().sink { _ in texts += 1 }
        for _ in 0..<30 { b.pass(0.1) }
        #expect(texts == 3); withExtendedLifetime(watch) {}
    }

    // MARK: Look
    @Test func coloursNearTheEnd() {
        let b = Bench(), id = b.add(.countdown(seconds: 120), overrun: true); let red = ProColor(1, 0, 0)
        var s = TimerStyle(); s.warnings = [.init(seconds: 60, color: .white), .init(seconds: 10, color: red)]; b.tools.settings.setStyle(s, for: id)
        _ = b.run(.timer(id, .start)); #expect(b.live.timerColor[id] == nil)
        b.pass(59.9); #expect(b.live.timerColor[id] == nil); b.pass(0.1); #expect(b.live.timerColor[id] == .white); b.pass(50); #expect(b.live.timerColor[id] == red); b.pass(10); #expect(b.live.timerColor[id] == red)
        b.pass(1); #expect(b.live.timerColor[id] == .timerOverrun); _ = b.run(.timer(id, .reset)); #expect(b.live.timerColor[id] == nil)
    }
    @Test func formats() {
        func t(_ v: Double, _ f: TimerFormat, down: Bool = false) -> String { TimerMath.text(v, f, countsDown: down) }
        #expect(t(3905, .automatic) == "1:05:05"); #expect(t(65, .automatic) == "1:05"); #expect(t(65, .hours) == "0:01:05"); #expect(t(3905, .minutes) == "65:05"); #expect(t(5, .minutes) == "00:05")
        #expect(t(3905, .seconds) == "3905"); #expect(t(3905, .hoursMinutes) == "1:05"); #expect(t(65.27, .tenths) == "1:05.2"); #expect(t(65.27, .tenths, down: true) == "1:05.3")
        #expect(t(0.2, .automatic, down: true) == "0:01"); #expect(t(-0.2, .automatic, down: true) == "0:00"); #expect(t(-1.5, .automatic, down: true) == "-0:01")
    }
    @Test func wakesExactlyWhenSomethingChanges() {
        let s = TimerStyle()
        func near(_ a: Double, _ b: Double) -> Bool { abs(a - b) < 0.002 }
        #expect(near(TimerMath.untilChange(299.6, remaining: 299.6, s, countsDown: true), 0.6)); #expect(near(TimerMath.untilChange(300, remaining: 300, s, countsDown: true), 1))
        #expect(near(TimerMath.untilChange(4.25, remaining: nil, s, countsDown: false), 0.75)); #expect(near(TimerMath.untilChange(-0.3, remaining: -0.3, s, countsDown: true), 0.7))
        var m = s; m.format = .hoursMinutes // the colour changes in the middle of a shown minute
        m.warnings = [.init(seconds: 90, color: .white)]; #expect(near(TimerMath.untilChange(100, remaining: 100, m, countsDown: true), 10))
    }
    @Test func readsTypedLengths() {
        for (s, v) in [("5", 300.0), ("5:00", 300), ("1:30:00", 5400), ("90s", 90), ("1h 30m", 5400), ("1.5m", 90), ("0:30", 30), (" 2m ", 120)] { #expect(Lengths.parse(s) == v, "\(s)") }
        for s in ["", "abc", "1:2:3:4", "5x", "-5", "1:-2", "h", "999999999"] { #expect(Lengths.parse(s) == nil, "\(s)") }
    }
}
