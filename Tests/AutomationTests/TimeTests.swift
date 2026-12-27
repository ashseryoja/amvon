import AVFoundation
import Foundation
import Testing
import Core
import ProFormat
@testable import Automation

/// Writes linear timecode the way a tape machine would: a level change at every bit and another inside each 1.
func ltc(from start: Timecode, frames: Int, sampleRate: Double, level: Float = 0.5, noise: Float = 0, speed: Double = 1) -> [Float] {
    var out: [Float] = [], high = false, edge = 0.0
    let half = sampleRate / (start.rate.perSecond * speed) / 160
    var random = SystemRandomNumberGenerator()
    for f in 0..<frames {
        let t = Timecode(count: start.count + f, rate: start.rate); var bits = [Int](repeating: 0, count: 80)
        func put(_ v: Int, _ at: Int, _ w: Int) { for i in 0..<w { bits[at + i] = v >> i & 1 } }
        put(t.frames % 10, 0, 4); put(t.frames / 10, 8, 2); put(t.rate == .ntscDrop ? 1 : 0, 10, 1); put(t.seconds % 10, 16, 4); put(t.seconds / 10, 24, 3); put(t.minutes % 10, 32, 4); put(t.minutes / 10, 40, 3); put(t.hours % 10, 48, 4); put(t.hours / 10, 56, 2)
        put(0b1011_1111_1111_1100, 64, 16)
        for b in bits {
            for part in 0..<2 {
                if part == 0 || b == 1 { high.toggle() }
                edge += half
                while Double(out.count) < edge { out.append((high ? level : -level) + (noise > 0 ? Float.random(in: -noise...noise, using: &random) : 0)) }
            }
        }
    }
    return out
}

@Suite struct TimecodeArithmetic {
    @Test(arguments: Timecode.Rate.allCases) func countsThereAndBack(_ r: Timecode.Rate) {
        for c in [0, 1, 29, 1799, 1800, 1801, 17981, 17982, 17983, 107_892, 1_000_003, 2_000_000] { let t = Timecode(count: c, rate: r); #expect(t.isValid); #expect(t.count == c, "\(t.text)") }
    }
    @Test func dropFrameSkipsTheRightNumbers() {
        #expect(Timecode(count: 1799, rate: .ntscDrop).text == "00:00:59;29"); #expect(Timecode(count: 1800, rate: .ntscDrop).text == "00:01:00;02"); #expect(Timecode(count: 17982, rate: .ntscDrop).text == "00:10:00;00")
        #expect(abs(Timecode(hours: 1, rate: .ntscDrop).time - 3600) < 0.01)
    }
    @Test func readsTypedTimes() {
        #expect(Timecode(text: "01:02:03:04", rate: .pal25)?.count == 93079); #expect(Timecode(text: "2:30", rate: .pal25)?.time == 150); #expect(Timecode(text: "90", rate: .pal25)?.time == 90)
        for bad in ["", "abc", "1:2:3:4:5", "00:61:00:00", "00:00:00:25", "25:00:00:00", "-1"] { #expect(Timecode(text: bad, rate: .pal25) == nil, "\(bad)") }
    }
}

@Suite struct LinearTimecode {
    @Test(arguments: [(Timecode.Rate.film24, 48000.0), (.pal25, 44100), (.video30, 48000), (.ntscDrop, 48000), (.pal25, 96000)])
    func readsEveryFrame(_ rate: Timecode.Rate, _ sampleRate: Double) {
        let start = Timecode(hours: 1, minutes: 2, seconds: 58, frames: 20, rate: rate)
        var d = LTCDecoder(sampleRate: sampleRate); let found = d.read(ltc(from: start, frames: 60, sampleRate: sampleRate))
        // The first frame may be lost while the reader finds the beat, and the last ends with the signal. Without a second frame the rate is unknown.
        #expect(found.count >= 57, "\(found.count)"); #expect(found.last?.timecode.rate == rate)
        for (a, b) in zip(found, found.dropFirst()) { #expect(b.timecode.count == a.timecode.count + 1) }
        #expect((found.last?.timecode.count ?? 0) >= start.count + 58)
    }
    @Test func copesWithNoiseLevelAndSpeed() {
        let start = Timecode(hours: 10, rate: .pal25)
        for (level, noise, speed) in [(Float(0.02), Float(0.001), 1.0), (0.9, 0.08, 1), (0.5, 0, 0.92), (0.5, 0, 1.08)] {
            var d = LTCDecoder(sampleRate: 48000, rate: .pal25); let f = d.read(ltc(from: start, frames: 50, sampleRate: 48000, level: level, noise: noise, speed: speed))
            #expect(f.count >= 45, "level \(level) noise \(noise) speed \(speed): \(f.count)"); #expect(f.allSatisfy { (start.count..<start.count + 50).contains($0.timecode.count) })
        }
    }
    @Test func findsNothingInOtherSound() {
        var d = LTCDecoder(sampleRate: 48000)
        #expect(d.read((0..<96000).map { Float(sin(Double($0) * 0.13)) }).isEmpty); #expect(d.read((0..<96000).map { _ in Float.random(in: -1...1) }).isEmpty); #expect(d.read([Float](repeating: 0, count: 48000)).isEmpty)
        #expect(d.read(ltc(from: Timecode(rate: .pal25), frames: 20, sampleRate: 48000)).count > 14) // and still recovers
    }
    @Test func readsMIDITimecode() {
        let t = Timecode(hours: 13, minutes: 45, seconds: 52, frames: 21, rate: .pal25)
        let n = [t.frames & 15, t.frames >> 4, t.seconds & 15, t.seconds >> 4, t.minutes & 15, t.minutes >> 4, t.hours & 15, t.hours >> 4 | 1 << 1]
        var d = MTCDecoder(); var last: Timecode?
        for (i, v) in n.enumerated() { last = d.read(MIDIMessage([0xf1, UInt8(i << 4 | v)])!)?.timecode; #expect((last != nil) == (i == 7)) }
        #expect(last?.count == t.count + 2); #expect(last?.rate == .pal25)
        for i in [0, 1, 3, 4, 5, 6, 7] { #expect(d.read(MIDIMessage([0xf1, UInt8(i << 4)])!) == nil) } // a lost piece spoils the round
        let full = d.read(MIDIMessage([0xf0, 0x7f, 0x7f, 1, 1, 0x61, 2, 3, 4, 0xf7])!)
        #expect(full?.timecode == Timecode(hours: 1, minutes: 2, seconds: 3, frames: 4, rate: .video30)); #expect(full?.isRunning == false)
    }
    @MainActor @Test func followsAFileThroughTheApp() async throws {
        let c = temporaryContext(), s = TimecodeService(c.live), rate = 48000.0
        let url = c.workspace.root.appendingPathComponent("ltc.wav"), signal = ltc(from: Timecode(hours: 1, rate: .pal25), frames: 40, sampleRate: rate)
        let format = AVAudioFormat(standardFormatWithSampleRate: rate, channels: 2)!, b = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: AVAudioFrameCount(signal.count))!
        b.frameLength = b.frameCapacity; for i in signal.indices { b.floatChannelData![0][i] = 0; b.floatChannelData![1][i] = signal[i] }
        do { let f = try AVAudioFile(forWriting: url, settings: format.settings); try f.write(from: b) }
        var seen: [Double] = [], ended = false
        s.changed = { if let t = $0 { seen.append(t) } else { ended = true } }
        s.settings.file = url.path; s.settings.channel = 1; s.start()
        #expect(await until { s.state == .locked }); #expect(c.live.timecode.hasPrefix("01:00:0"))
        #expect(await until { s.state == .off }); #expect(ended); #expect(c.live.timecode.isEmpty); #expect(abs((seen.last ?? 0) - 3601.6) < 0.1); #expect(seen == seen.sorted())
    }
}

@Suite struct Schedules {
    let calendar: Calendar = { var c = Calendar(identifier: .gregorian); c.timeZone = TimeZone(identifier: "America/New_York")!; return c }()
    func date(_ y: Int, _ mo: Int, _ d: Int, _ h: Int, _ mi: Int = 0, _ s: Int = 0) -> Date { calendar.date(from: DateComponents(year: y, month: mo, day: d, hour: h, minute: mi, second: s))! }
    func event(_ w: ScheduledEvent.When, since: Date) -> ScheduledEvent { ScheduledEvent(when: w, command: .nextSlide, since: since) }

    @Test func weeklyFindsTheNearestDay() {
        let e = event(.weekly(days: [1, 4], hour: 10, minute: 30, second: 0), since: .distantPast) // Sunday and Wednesday
        #expect(e.next(after: date(2026, 6, 1, 12), calendar) == date(2026, 6, 3, 10, 30)); #expect(e.next(after: date(2026, 6, 3, 10, 30), calendar) == date(2026, 6, 7, 10, 30))
        #expect(event(.weekly(days: [], hour: 1, minute: 0, second: 0), since: .distantPast).next(after: date(2026, 6, 1, 12), calendar) == nil)
    }
    @Test func keepsClockTimeWhenClocksChange() {
        let e = event(.weekly(days: Set(1...7), hour: 10, minute: 0, second: 0), since: .distantPast)
        #expect(e.next(after: date(2026, 3, 7, 11), calendar) == date(2026, 3, 8, 10)); #expect(date(2026, 3, 8, 10).timeIntervalSince(date(2026, 3, 7, 10)) == 23 * 3600)
        #expect(e.next(after: date(2026, 10, 31, 11), calendar) == date(2026, 11, 1, 10)); #expect(date(2026, 11, 1, 10).timeIntervalSince(date(2026, 10, 31, 10)) == 25 * 3600)
    }
    @Test func skippedHourRunsOnceAndRepeatedHourRunsOnce() {
        let e = event(.weekly(days: Set(1...7), hour: 2, minute: 30, second: 0), since: .distantPast)
        #expect(e.next(after: date(2026, 3, 8, 0), calendar) == date(2026, 3, 8, 3)); #expect(e.next(after: date(2026, 3, 8, 3), calendar) == date(2026, 3, 9, 2, 30))
        let twice = event(.weekly(days: Set(1...7), hour: 1, minute: 30, second: 0), since: .distantPast), first = twice.next(after: date(2026, 11, 1, 0), calendar)!
        #expect(first == date(2026, 11, 1, 0).addingTimeInterval(5400)); #expect(twice.next(after: first, calendar) == date(2026, 11, 2, 1, 30))
    }
    @Test func lateEventRunsOnceWithinTheLimit() {
        var e = event(.weekly(days: Set(1...7), hour: 10, minute: 0, second: 0), since: date(2026, 6, 1, 0))
        #expect(e.due(at: date(2026, 6, 20, 10, 4), limit: 300, calendar) == date(2026, 6, 20, 10)); #expect(e.due(at: date(2026, 6, 20, 10, 6), limit: 300, calendar) == nil)
        #expect(e.due(at: date(2026, 6, 20, 12), limit: 5 * 86400, calendar) == date(2026, 6, 20, 10)) // five missed days, one run
        e.lastRun = date(2026, 6, 20, 10, 4); #expect(e.due(at: date(2026, 6, 20, 10, 4, 30), limit: 300, calendar) == nil); #expect(e.due(at: date(2026, 6, 21, 10), limit: 300, calendar) != nil)
        e.isOn = false; #expect(e.due(at: date(2026, 6, 21, 10), limit: 300, calendar) == nil)
        #expect(event(.once(date(2026, 6, 1, 9)), since: date(2026, 6, 1, 9, 1)).due(at: date(2026, 6, 1, 9, 2), limit: 300, calendar) == nil) // made after its time
    }
    @MainActor @Test func schedulerRunsMarksAndGoesOn() async {
        let c = temporaryContext(), s = Scheduler(Store(c.workspace.root.appendingPathComponent("schedule.json")), limit: 300); var ran: [Command] = []
        s.run = { ran.append($0); return true }; s.title = { "\($0)" }
        let now = Date()
        var late = ScheduledEvent(when: .once(now.addingTimeInterval(-60)), command: .clearAll); late.since = now.addingTimeInterval(-600)
        var tooLate = ScheduledEvent(when: .once(now.addingTimeInterval(-400)), command: .record(true)); tooLate.since = now.addingTimeInterval(-600)
        s.store.items = [late, tooLate, ScheduledEvent(when: .once(now.addingTimeInterval(0.4)), command: .nextSlide)]
        #expect(await until { ran.count == 2 }); #expect(ran == [.clearAll, .nextSlide]); #expect(abs(Date().timeIntervalSince(now) - 0.4) < 0.35)
        s.check(); s.check(); #expect(ran.count == 2); #expect(s.log.count == 2); #expect(s.store.items[0].isOn == false); #expect(s.next == nil)
    }
}
