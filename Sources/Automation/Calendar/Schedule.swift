import Foundation
import AppKit
import Combine
import Core

struct ScheduledEvent: Codable, Equatable, Identifiable, Sendable {
    enum When: Codable, Equatable, Sendable {
        case once(Date)
        /// Days as `Calendar` counts them, 1 = Sunday. The time is on the clock, not an interval, so it stays right when clocks change.
        case weekly(days: Set<Int>, hour: Int, minute: Int, second: Int)
    }
    var id = UUID(); var name = ""; var isOn = true; var when: When; var command: Command?
    var lastRun: Date?
    /// Times before this are not made up for: the event did not exist yet or was off.
    var since = Date()

    func next(after d: Date, _ calendar: Calendar) -> Date? {
        switch when {
        case .once(let t): return t > d ? t : nil
        case .weekly(let days, let h, let m, let s):
            // A time skipped in spring runs when the clock jumps past it; a time that comes twice in autumn runs the first time.
            return days.compactMap { w in
                calendar.nextDate(after: d, matching: DateComponents(hour: h, minute: m, second: s, weekday: w), matchingPolicy: .nextTime, repeatedTimePolicy: .first, direction: .forward)
            }.min()
        }
    }
    /// The latest time in the half-open range `(from, to]`.
    func latest(from: Date, to: Date, _ calendar: Calendar) -> Date? {
        guard from < to else { return nil }
        var hit: Date?, at = from
        while let n = next(after: at, calendar), n <= to { hit = n; at = n }
        return hit
    }
    /// When this should have run and did not, if that was not too long ago. However many times were missed, the answer is one.
    func due(at now: Date, limit: TimeInterval, _ calendar: Calendar) -> Date? {
        guard isOn, command != nil else { return nil }
        return latest(from: max(since, lastRun ?? .distantPast, now.addingTimeInterval(-limit - 0.001)), to: now, calendar)
    }
}

/// Runs scheduled commands and wakes up again after sleep, clock and time zone changes.
@MainActor final class Scheduler: ObservableObject {
    struct Entry: Identifiable { let id = UUID(); let date: Date, text: String, ok: Bool }
    let store: Store<ScheduledEvent>
    /// How late an event may still run, in seconds.
    @Published var limit: Double
    @Published private(set) var log: [Entry] = []
    @Published private(set) var next: Date?
    var run: (Command) -> Bool = { _ in false }
    var title: (Command) -> String = { _ in "" }
    private var timer: DispatchSourceTimer?, bag: Set<AnyCancellable> = [], checking = false
    /// Every event as it was last seen, also those that were deleted since, and when each ran.
    private var seen: [UUID: ScheduledEvent] = [:], gone: Set<UUID> = [], ran: [UUID: Date] = [:]

    init(_ store: Store<ScheduledEvent>, limit: Double) {
        self.store = store; self.limit = limit; settle(Date())
        store.$items.dropFirst().receive(on: DispatchQueue.main).sink { [weak self] _ in self?.check(); self?.objectWillChange.send() }.store(in: &bag)
        for (center, name) in [(NSWorkspace.shared.notificationCenter, NSWorkspace.didWakeNotification), (.default, .NSSystemClockDidChange), (.default, .NSSystemTimeZoneDidChange), (.default, .NSCalendarDayChanged)] {
            center.publisher(for: name).receive(on: DispatchQueue.main).sink { [weak self] _ in self?.check() }.store(in: &bag)
        }
    }
    var calendar: Calendar { var c = Calendar(identifier: .gregorian); c.timeZone = .autoupdatingCurrent; return c }

    /// An event that is turned on, moved to another time or brought back does not make up for what it missed until now, and undo does not let one run twice.
    private func settle(_ now: Date) {
        var list = store.items
        for i in list.indices {
            let e = list[i]
            if let t = ran[e.id], t > e.lastRun ?? .distantPast { list[i].lastRun = t }
            guard let was = seen[e.id] else { continue }
            let isNew = gone.contains(e.id) || was.when != e.when || (e.isOn && !was.isOn) || (was.command == nil && e.command != nil)
            list[i].since = isNew ? max(e.since, now) : max(e.since, was.since)
        }
        if list != store.items { store.items = list }
        for e in list { seen[e.id] = e }
        gone = Set(seen.keys).subtracting(list.map(\.id))
    }
    func check(_ now: Date = Date()) {
        guard !checking else { return }
        checking = true; defer { checking = false }
        settle(now)
        let cal = calendar
        let due = store.items.compactMap { e in e.due(at: now, limit: limit, cal).map { (e, $0) } }.sorted { $0.1 < $1.1 }
        // Marked before running, so a command that takes long or fails cannot start twice.
        for (e, _) in due { if let i = store.items.firstIndex(where: { $0.id == e.id }) { store.items[i].lastRun = now; if case .once = e.when { store.items[i].isOn = false }; ran[e.id] = now; seen[e.id] = store.items[i] } }
        for (e, t) in due { if let c = e.command {
            let ok = run(c), late = now.timeIntervalSince(t) > 2
            log.insert(Entry(date: now, text: (e.name.isEmpty ? title(c) : e.name) + (late ? ", late" : "") + (ok ? "" : ": could not run"), ok: ok), at: 0)
        } }
        if log.count > 50 { log.removeLast(log.count - 50) }
        next = store.items.filter { $0.isOn && $0.command != nil }.compactMap { $0.next(after: now, cal) }.min()
        timer?.cancel(); timer = nil
        guard let next else { return }
        // The wall clock counts sleep as well. The hourly look covers changes nobody announced.
        let t = DispatchSource.makeTimerSource(queue: .main)
        t.schedule(wallDeadline: .now() + min(3600, max(0.001, next.timeIntervalSince(now))), leeway: .milliseconds(5))
        t.setEventHandler { [weak self] in MainActor.assumeIsolated { self?.check() } }
        t.resume(); timer = t
    }
    /// The next few runs of everything that is on.
    func upcoming(_ n: Int, after d: Date = Date()) -> [(event: ScheduledEvent, date: Date)] {
        let cal = calendar; var out: [(event: ScheduledEvent, date: Date)] = []
        for e in store.items where e.isOn && e.command != nil { var at = d; for _ in 0..<n { guard let t = e.next(after: at, cal) else { break }; out.append((e, t)); at = t } }
        return Array(out.sorted { $0.date < $1.date }.prefix(n))
    }
}
