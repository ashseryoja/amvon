import AppKit
import Combine
import Core
import ProFormat
import Render

/// Runs timers, the timer shown over the slides, props that leave by themselves and the clock on props.
/// It sleeps until the next moment something visible changes, then works everything out from the clock again.
@MainActor final class LiveEngine: ObservableObject {
    let context: AppContext, settings: LiveToolsSettings, clock: LiveClock, problems: Problems
    @Published private(set) var runs: [UUID: TimerRun] = [:]
    /// Uptime at which a prop goes away by itself.
    @Published private(set) var deadlines: [UUID: Double] = [:]

    private var kinds: [UUID: TimerSpec.Kind] = [:]
    private var minute: Int?, wake: Timer?, activity: NSObjectProtocol?, bag: Set<AnyCancellable> = []
    /// What the shown timer was drawn from, so its slide is only made again when that changes.
    private struct Face: Equatable { var id: UUID, name: String, look: TimerLook, size: ProSize }
    private var face: Face?
    private let runsByItself: Bool
    private var live: LiveState { context.live }
    private var workspace: Workspace { context.workspace }

    init(_ context: AppContext, settings: LiveToolsSettings, problems: Problems, clock: LiveClock = SystemClock(), runsByItself: Bool = true) {
        self.context = context; self.settings = settings; self.problems = problems; self.clock = clock; self.runsByItself = runsByItself
        // This publishes just before the value changes, so it only notes what is new; `update` does the rest a moment later.
        live.$props.sink { [weak self] in self?.note($0) }.store(in: &bag)
        for p in [workspace.timers.objectWillChange.eraseToAnyPublisher(), workspace.props.objectWillChange.eraseToAnyPublisher(), settings.objectWillChange.eraseToAnyPublisher()] {
            p.sink { [weak self] _ in self?.schedule(0) }.store(in: &bag)
        }
        // Timers of the run loop stand still while the Mac sleeps, and the wall clock may be set by hand.
        for (center, name) in [(NSWorkspace.shared.notificationCenter, NSWorkspace.didWakeNotification), (.default, .NSSystemClockDidChange), (.default, .NSSystemTimeZoneDidChange)] {
            center.publisher(for: name).sink { [weak self] n in MainActor.assumeIsolated {
                if n.name == .NSSystemTimeZoneDidChange { self?.retarget() }
                self?.schedule(0)
            } }.store(in: &bag)
        }
        update()
    }
    private var propIDs: Set<UUID> = []
    private func note(_ now: [UUID]) {
        for id in propIDs.subtracting(now) { deadlines[id] = nil }
        for id in now where !propIDs.contains(id) || deadlines[id] == nil {
            if let s = workspace.props.items.first(where: { $0.id == id })?.autoClearAfter, s > 0 { deadlines[id] = clock.uptime + s }
        }
        propIDs = Set(now)
        schedule(0)
    }

    // MARK: Timers
    func spec(_ id: UUID) -> TimerSpec? { workspace.timers.items.first { $0.id == id } }
    func run(_ id: UUID) -> TimerRun { runs[id] ?? TimerRun() }
    /// Seconds on the timer now.
    func value(_ id: UUID) -> Double? { spec(id).flatMap { TimerMath.value($0, run(id), now: clock.now, uptime: clock.uptime) } }

    @discardableResult func timer(_ id: UUID, _ command: Command.TimerCommand) -> Bool {
        guard let s = spec(id) else { return false }
        var r = run(id)
        switch command {
        case .start:
            if r.phase == .running { return true }
            if r.phase == .finished { r = TimerRun() }
            if case .until(let t) = s.kind {
                if r.phase != .paused || r.target.map({ $0 <= clock.now && !s.allowsOverrun }) ?? true { r.target = TimerMath.target(t, from: clock.now, allowsOverrun: s.allowsOverrun, calendar: clock.calendar) }
                r.held = nil
            } else { r.since = clock.uptime }
            r.phase = .running
        case .stop:
            guard r.phase == .running else { return true }
            if let t = r.target { r.held = t.timeIntervalSince(clock.now) }
            r.banked += r.since.map { max(0, clock.uptime - $0) } ?? 0; r.since = nil; r.phase = .paused
        case .reset: r = TimerRun()
        }
        runs[id] = r == TimerRun() ? nil : r
        update()
        return true
    }
    func allTimers(_ c: Command.TimerCommand) { workspace.timers.items.forEach { timer($0.id, c) } }

    /// Gives a timer more or less time without touching its settings; reset takes it back.
    func adjust(_ id: UUID, by d: Double) {
        guard let s = spec(id), let v = value(id) else { return }
        var r = run(id)
        if r.phase == .finished {
            guard let left = TimerMath.remaining(s, v + d), left > 0 else { return }
            if case .until = s.kind { r.target = clock.now.addingTimeInterval(-r.shift); r.held = nil } else { r.since = clock.uptime }
            r.phase = .running
        }
        r.shift += d
        if r.phase != .running, !s.allowsOverrun || !TimerMath.countsDown(s), v + d < 0 { r.shift -= v + d }
        runs[id] = r == TimerRun() ? nil : r
        update()
    }
    private func retarget() {
        for s in workspace.timers.items { if case .until(let t) = s.kind, runs[s.id]?.phase == .running { runs[s.id]?.target = TimerMath.target(t, from: clock.now, allowsOverrun: s.allowsOverrun, calendar: clock.calendar) } }
    }
    /// What a settings change means for a timer that is already in motion.
    private func reconcile(_ s: TimerSpec, _ r: inout TimerRun) {
        guard let old = kinds.updateValue(s.kind, forKey: s.id), old != s.kind, r.phase != .idle else { return }
        switch (old, s.kind) {
        case (.countdown, .countdown), (.elapsed, .elapsed): if r.phase == .finished { r = TimerRun() }
        case (.until, .until(let t)): if r.phase == .running { r.target = TimerMath.target(t, from: clock.now, allowsOverrun: s.allowsOverrun, calendar: clock.calendar) } else { r = TimerRun() }
        default: r = TimerRun()
        }
    }
    private func finish(_ s: TimerSpec, _ r: inout TimerRun, now: Date, uptime: Double) {
        guard r.phase == .running, !s.allowsOverrun, let v = TimerMath.value(s, r, now: now, uptime: uptime), let left = TimerMath.remaining(s, v), left <= 0.0005 else { return }
        r.phase = .finished; r.since = nil; r.target = nil
        switch s.kind {
        case .countdown(let t): r.banked = t + r.shift
        case .elapsed(let from, let to): r.banked = (to ?? 0) - from - r.shift
        case .until: r.held = -r.shift
        }
    }

    // MARK: On the screen
    /// One timer at a time: they share a look, so they would share a place too.
    @discardableResult func show(timer id: UUID, on: Bool) -> Bool {
        guard on else { if live.shownTimer?.id == id { live.shownTimer = nil }; return true }
        guard let s = spec(id) else { return false }
        // A time of day has nothing to show before it runs, and nothing to wait for either.
        if case .until = s.kind, run(id).phase == .idle { timer(id, .start) }
        draw(s)
        return true
    }
    private func draw(_ s: TimerSpec) {
        let new = Face(id: s.id, name: s.name, look: settings.config.timerLook, size: PropArt.canvas(context))
        guard new != face || live.shownTimer?.id != s.id else { return }
        face = new
        live.shownTimer = LiveTimer(id: s.id, slide: TimerArt.slide(new.look, for: s, on: new.size), transition: new.look.transition)
    }

    // MARK: Props
    func show(prop id: UUID, on: Bool) {
        guard on else { if live.props.contains(id) { live.props.removeAll { $0 == id } }; return }
        guard workspace.props.items.contains(where: { $0.id == id }) else { problems.report(.missing("prop", id.uuidString)); return }
        deadlines[id] = nil; propIDs.remove(id)
        let next = settings.config.onePropAtATime ? [id] : live.props.contains(id) ? live.props : live.props + [id]
        live.props = next
    }
    // MARK: Working out the present
    func update() {
        let now = clock.now, up = clock.uptime
        var next = Double.infinity, text: [UUID: String] = [:], seconds: [UUID: Double] = [:], colors: [UUID: ProColor] = [:], new: [UUID: TimerRun] = [:]
        let tenths = needsTenths
        for s in workspace.timers.items {
            var r = run(s.id)
            reconcile(s, &r); finish(s, &r, now: now, uptime: up)
            if r != TimerRun() { new[s.id] = r }
            guard let v = TimerMath.value(s, r, now: now, uptime: up) else { text[s.id] = ""; continue }
            let style = settings.style(s.id), left = TimerMath.remaining(s, v), down = TimerMath.countsDown(s)
            text[s.id] = TimerMath.text(v, style.format, countsDown: down); seconds[s.id] = TimerMath.rounded(v, tenths: tenths, countsDown: down)
            if r.phase != .idle, let c = TimerMath.color(left, style) { colors[s.id] = c }
            if r.phase == .running {
                next = min(next, TimerMath.untilChange(v, remaining: left, style, countsDown: down))
                // Slides from ProPresenter show timers in a format of their own, down to parts of a second.
                if tenths || (style.format == .hoursMinutes && live.slide != nil) { var own = TimerStyle(); own.format = tenths ? .tenths : .automatic; next = min(next, TimerMath.untilChange(v, remaining: nil, own, countsDown: down)) }
            }
        }
        kinds = kinds.filter { text[$0.key] != nil }
        if new != runs { runs = new }
        if live.timerText != text { live.timerText = text }
        if live.timerSeconds != seconds { live.timerSeconds = seconds }
        if live.timerColor != colors { live.timerColor = colors }
        if let id = live.shownTimer?.id { if let s = spec(id) { draw(s) } else { live.shownTimer = nil } }

        let due = Set(deadlines.filter { $0.value <= up + 0.0005 }.keys)
        let props = live.props.filter { id in !due.contains(id) && workspace.props.items.contains { $0.id == id } }
        if props.count != live.props.count { live.props = props }
        if !due.isEmpty { deadlines = deadlines.filter { !due.contains($0.key) } }
        if let d = deadlines.values.min() { next = min(next, d - up) }

        updateClocks(now, &next)

        schedule(next)
    }
    /// Whether a slide on air shows parts of a second. Its look says so only in files made elsewhere.
    private var needsTenths: Bool {
        [live.slide?.slide, live.slide?.next, live.announcement?.slide].contains { $0.map(LiveValues.showsTenths) ?? false } || live.props.contains { id in workspace.props.items.first { $0.id == id }.map { LiveValues.showsTenths(PropArt.slide($0.slide)) } ?? false }
    }
    private func updateClocks(_ now: Date, _ next: inout Double) {
        guard live.props.contains(where: { id in workspace.props.items.first { $0.id == id }.map { PropArt.showsClock($0.slide) } ?? false }) else { return }
        // The clock is filled in while drawing, so outputs only need a nudge when the minute changes.
        let shown = Int(now.timeIntervalSinceReferenceDate / 60)
        if shown != minute { if minute != nil { live.objectWillChange.send() }; minute = shown }
        next = min(next, 60 - now.timeIntervalSinceReferenceDate.truncatingRemainder(dividingBy: 60) + 0.002)
    }

    private func schedule(_ delay: Double) {
        guard runsByItself else { return }
        wake?.invalidate(); wake = nil
        guard delay.isFinite else { if let a = activity { ProcessInfo.processInfo.endActivity(a); activity = nil }; return }
        // Without this the system slows timers down whenever another app is in front.
        if activity == nil { activity = ProcessInfo.processInfo.beginActivity(options: .userInitiatedAllowingIdleSystemSleep, reason: "Live timers are running") }
        let t = Timer(timeInterval: max(0, delay) + (delay > 0 ? 0.002 : 0), repeats: false) { [weak self] _ in MainActor.assumeIsolated { self?.update() } }
        RunLoop.main.add(t, forMode: .common)
        wake = t
    }
}
