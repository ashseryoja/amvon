import Foundation
import Core
import ProFormat

/// Time as the live tools see it. Tests supply their own.
protocol LiveClock {
    /// Wall clock, for times of day.
    var now: Date { get }
    /// Seconds that only ever grow, also while the Mac sleeps, whatever happens to the wall clock.
    var uptime: Double { get }
    var calendar: Calendar { get }
}
struct SystemClock: LiveClock {
    var now: Date { Date() }
    var uptime: Double { Double(clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW)) / 1e9 }
    var calendar: Calendar { Calendar.current }
}

/// One timer in motion. Holds moments, never a running count, so it cannot drift.
struct TimerRun: Equatable {
    enum Phase: Equatable { case idle, running, paused, finished }
    var phase = Phase.idle
    /// Time counted before the current stretch, and the uptime at which that stretch began.
    var banked = 0.0, since: Double?
    /// The moment a time-of-day timer counts to.
    var target: Date?
    /// Minutes the operator added or took away.
    var shift = 0.0
    /// What a stopped time-of-day timer shows.
    var held: Double?
}

enum TimerMath {
    /// A time of day that passed no longer ago than this counts as overrun, not as tomorrow.
    static let overrunWindow = 3 * 3600.0

    /// Seconds on the timer: left for countdowns, passed for elapsed ones. Nil when a time-of-day timer is not started.
    static func value(_ spec: TimerSpec, _ run: TimerRun, now: Date, uptime: Double) -> Double? {
        let passed = run.banked + (run.since.map { max(0, uptime - $0) } ?? 0)
        switch spec.kind {
        case .countdown(let s): return s + run.shift - passed
        case .elapsed(let from, _): return from + run.shift + passed
        case .until:
            guard run.phase == .running, let t = run.target else { return run.held.map { $0 + run.shift } }
            return t.timeIntervalSince(now) + run.shift
        }
    }
    /// Seconds until the end, or nil when there is no end.
    static func remaining(_ spec: TimerSpec, _ value: Double) -> Double? {
        switch spec.kind {
        case .countdown, .until: value
        case .elapsed(let from, let to): to.flatMap { $0 > from ? $0 - value : nil }
        }
    }
    static func endValue(_ spec: TimerSpec) -> Double {
        if case .elapsed(_, let to?) = spec.kind { return to }
        return 0
    }
    static func countsDown(_ spec: TimerSpec) -> Bool { if case .elapsed = spec.kind { false } else { true } }

    /// Next moment with this time of day, found through the calendar so that days with a clock change stay right.
    static func target(_ secondsFromMidnight: Double, from now: Date, allowsOverrun: Bool, calendar: Calendar) -> Date {
        let s = Int(secondsFromMidnight.rounded()) %% 86400
        let at = DateComponents(hour: s / 3600, minute: s / 60 % 60, second: s % 60)
        if allowsOverrun, let last = calendar.nextDate(after: now, matching: at, matchingPolicy: .nextTime, direction: .backward), now.timeIntervalSince(last) < overrunWindow { return last }
        return calendar.nextDate(after: now.addingTimeInterval(-0.001), matching: at, matchingPolicy: .nextTime) ?? now
    }

    // MARK: Display
    /// Whole display units: countdowns round up, so 5:00 stays for the first second and 0:00 appears exactly at the end.
    private static func units(_ v: Double, _ f: TimerFormat, down: Bool) -> Int {
        let ms = Int((v * 1000).rounded()), u = unit(f)
        return down ? -((-ms) /% u) : ms /% u
    }
    private static func unit(_ f: TimerFormat) -> Int { switch f { case .tenths: 100; case .hoursMinutes: 60_000; default: 1000 } }

    /// The seconds behind the text, rounded the same way.
    static func rounded(_ v: Double, tenths: Bool, countsDown: Bool) -> Double { let f: TimerFormat = tenths ? .tenths : .automatic; return Double(units(v, f, down: countsDown) * unit(f)) / 1000 }
    static func text(_ v: Double, _ f: TimerFormat, countsDown: Bool) -> String {
        let n = units(v, f, down: countsDown), a = abs(n), sign = n < 0 ? "-" : ""
        func two(_ x: Int) -> String { x < 10 ? "0\(x)" : "\(x)" }
        func clock(_ s: Int) -> String { s >= 3600 ? "\(s / 3600):\(two(s / 60 % 60)):\(two(s % 60))" : "\(s / 60):\(two(s % 60))" }
        return sign + { switch f {
        case .automatic: clock(a)
        case .hours: "\(a / 3600):\(two(a / 60 % 60)):\(two(a % 60))"
        case .minutes: "\(two(a / 60)):\(two(a % 60))"
        case .seconds: "\(a)"
        case .hoursMinutes: "\(a / 60):\(two(a % 60))"
        case .tenths: clock(a / 10) + ".\(a % 10)"
        } }()
    }
    static func color(_ remaining: Double?, _ style: TimerStyle) -> ProColor? {
        guard let r = remaining.map({ ($0 * 1000).rounded() / 1000 }) else { return nil }
        if r < 0, let c = style.overrunColor { return c }
        return style.warnings.filter { r <= $0.seconds }.min { $0.seconds < $1.seconds }?.color
    }
    /// Seconds until the text or colour changes next, so the engine can sleep in between.
    static func untilChange(_ v: Double, remaining: Double?, _ style: TimerStyle, countsDown: Bool) -> Double {
        let u = Double(unit(style.format)) / 1000, n = Double(units(v, style.format, down: countsDown))
        var next = countsDown ? v - (n - 1) * u : (n + 1) * u - v
        if let r = remaining { for t in style.warnings.map(\.seconds) + [0] where r - t > 0.0005 { next = min(next, r - t) } }
        return max(next, 0.001)
    }
}

infix operator /%: MultiplicationPrecedence
infix operator %%: MultiplicationPrecedence
/// Division and remainder that round towards minus infinity.
func /% (a: Int, b: Int) -> Int { a >= 0 ? a / b : -((-a + b - 1) / b) }
func %% (a: Int, b: Int) -> Int { a - (a /% b) * b }

/// Lengths as people type them: "5", "5:00", "1:30:00", "90s", "5m", "1h 30m".
enum Lengths {
    static func parse(_ s: String) -> Double? {
        let s = s.trimmingCharacters(in: .whitespaces).lowercased().replacingOccurrences(of: ",", with: ".")
        guard !s.isEmpty else { return nil }
        if s.contains(where: { "hms".contains($0) }) {
            var total = 0.0, digits = "", used = false
            for c in s where c != " " {
                if c.isNumber || c == "." { digits.append(c); continue }
                guard let n = Double(digits), let k = ["h": 3600.0, "m": 60, "s": 1][String(c)] else { return nil }
                total += n * k; digits = ""; used = true
            }
            return used && digits.isEmpty && total <= 359_999 ? total : nil
        }
        let parts = s.split(separator: ":", omittingEmptySubsequences: false)
        guard parts.count <= 3 else { return nil }
        var total = 0.0
        for p in parts { guard let n = Double(p), n >= 0, n.isFinite else { return nil }; total = total * 60 + n }
        if parts.count == 1 { total *= 60 } // a bare number means minutes
        return total <= 359_999 ? total : nil
    }
    static func text(_ s: Double) -> String { TimerMath.text(s, .automatic, countsDown: false) }
}
