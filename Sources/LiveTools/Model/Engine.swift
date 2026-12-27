import AppKit
import Combine
import Core
import ProFormat

/// Runs timers, automatic clearing, clocks inside messages and the stage message.
/// It sleeps until the next moment something visible changes, then works everything out from the clock again.
@MainActor final class LiveEngine: ObservableObject {
    let context: AppContext, settings: LiveToolsSettings, clock: LiveClock, problems: Problems
    @Published private(set) var runs: [UUID: TimerRun] = [:]
    /// Uptime at which a live message or prop goes away by itself.
    @Published private(set) var deadlines: [UUID: Double] = [:]
    /// The message meant to be on stage, also during the dark moments of a flash.
    @Published private(set) var stage = ""
    @Published private(set) var isFlashing = false

    private var kinds: [UUID: TimerSpec.Kind] = [:]
    private var flips: [Double] = [], stageDeadline: Double?, writingStage = false
    private var clockText = "", wake: Timer?, activity: NSObjectProtocol?, bag: Set<AnyCancellable> = []
    private let runsByItself: Bool
    private var live: LiveState { context.live }
    private var workspace: Workspace { context.workspace }

    init(_ context: AppContext, settings: LiveToolsSettings, problems: Problems, clock: LiveClock = SystemClock(), runsByItself: Bool = true) {
        self.context = context; self.settings = settings; self.problems = problems; self.clock = clock; self.runsByItself = runsByItself
        // These publish just before the value changes, so they only note what is new; `update` does the rest a moment later.
        live.$messages.sink { [weak self] in self?.note($0.map(\.id), known: \.messageIDs, seconds: { s, id in s.workspace.messages.items.first { $0.id == id }?.autoClearAfter }); self?.messageIDs = Set($0.map(\.id)) }.store(in: &bag)
        live.$props.sink { [weak self] in self?.note($0, known: \.propIDs, seconds: { s, id in s.workspace.props.items.first { $0.id == id }?.autoClearAfter }); self?.propIDs = Set($0) }.store(in: &bag)
        live.$stageMessage.dropFirst().sink { [weak self] in
            guard let self, !self.writingStage else { return }
            self.stage = $0; self.flips = []; self.isFlashing = false; self.stageDeadline = nil
        }.store(in: &bag)
        for p in [workspace.timers.objectWillChange.eraseToAnyPublisher(), workspace.messages.objectWillChange.eraseToAnyPublisher(), workspace.props.objectWillChange.eraseToAnyPublisher(), settings.objectWillChange.eraseToAnyPublisher()] {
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
    private var messageIDs: Set<UUID> = [], propIDs: Set<UUID> = []
    private func note(_ now: [UUID], known: KeyPath<LiveEngine, Set<UUID>>, seconds: (LiveEngine, UUID) -> Double?) {
        let old = self[keyPath: known]
        for id in old.subtracting(now) { deadlines[id] = nil }
        for id in now where !old.contains(id) || deadlines[id] == nil {
            if let s = seconds(self, id), s > 0 { deadlines[id] = clock.uptime + s }
        }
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

    // MARK: Messages, props
    func show(message id: UUID, tokens: [String: String]) {
        guard let s = workspace.messages.items.first(where: { $0.id == id }) else { problems.report(.missing("message", id.uuidString)); return }
        let options = settings.options(id)
        var filled = tokens
        for f in Template.fields(s.template) where filled[f] == nil { filled[f] = options.values[f] ?? "" }
        filled.merge(clockTokens(s.template)) { $1 }
        deadlines[id] = nil; messageIDs.remove(id) // showing again starts the time again
        live.messages = live.messages.filter { $0.id != id } + [LiveMessage(id: id, tokens: filled)]
        if options.startsTimers { for t in Template.timers(s.template) where run(t).phase != .running { timer(t, .start) } }
        update()
    }
    func hide(message id: UUID) { if live.messages.contains(where: { $0.id == id }) { live.messages.removeAll { $0.id == id } } }
    func show(prop id: UUID, on: Bool) {
        guard on else { if live.props.contains(id) { live.props.removeAll { $0 == id } }; return }
        guard workspace.props.items.contains(where: { $0.id == id }) else { problems.report(.missing("prop", id.uuidString)); return }
        deadlines[id] = nil; propIDs.remove(id)
        let next = settings.config.onePropAtATime ? [id] : live.props.contains(id) ? live.props : live.props + [id]
        live.props = next
    }
    private func clockTokens(_ template: String) -> [String: String] {
        var out: [String: String] = [:]
        for p in Template.parts(template) {
            if p == .clockSeconds { out[Template.clockSecondsKey] = Template.seconds.string(from: clock.now) }
            if p == .date { out[Template.dateKey] = Template.date.string(from: clock.now) }
        }
        return out
    }

    // MARK: Stage message
    func showStage(_ text: String, flash: Bool) {
        let text = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !text.isEmpty else { clearStage(); return }
        stage = text; writeStage(text)
        stageDeadline = settings.config.defaults.stageAutoClear.flatMap { $0 > 0 ? clock.uptime + $0 : nil }
        flips = []; isFlashing = false
        remember(text)
        if flash { flashStage() }
        schedule(0)
    }
    func clearStage() { flips = []; isFlashing = false; stageDeadline = nil; stage = ""; writeStage("") }
    /// Switches the text off and on three times. Works on every output, because they only follow the text.
    func flashStage() {
        guard !stage.isEmpty else { return }
        let start = clock.uptime
        flips = (1...6).map { start + Double($0) * 0.3 }
        isFlashing = true
        schedule(0)
    }
    private func writeStage(_ s: String) {
        guard live.stageMessage != s else { return }
        writingStage = true; live.stageMessage = s; writingStage = false
    }
    private func remember(_ text: String) {
        var notes = settings.config.stageNotes
        let pinned = notes.first { $0.text == text }?.isPinned ?? false
        notes.removeAll { $0.text == text }
        notes.insert(StageNote(text: text, isPinned: pinned), at: 0)
        let recent = notes.filter { !$0.isPinned }.prefix(20)
        settings.config.stageNotes = notes.filter { $0.isPinned || recent.contains($0) }
    }

    // MARK: Working out the present
    func update() {
        let now = clock.now, up = clock.uptime
        var next = Double.infinity, text: [UUID: String] = [:], colors: [UUID: ProColor] = [:], new: [UUID: TimerRun] = [:]
        for s in workspace.timers.items {
            var r = run(s.id)
            reconcile(s, &r); finish(s, &r, now: now, uptime: up)
            if r != TimerRun() { new[s.id] = r }
            guard let v = TimerMath.value(s, r, now: now, uptime: up) else { text[s.id] = ""; continue }
            let style = settings.style(s.id), left = TimerMath.remaining(s, v), down = TimerMath.countsDown(s)
            text[s.id] = TimerMath.text(v, style.format, countsDown: down)
            if r.phase != .idle, let c = TimerMath.color(left, style) { colors[s.id] = c }
            if r.phase == .running { next = min(next, TimerMath.untilChange(v, remaining: left, style, countsDown: down)) }
        }
        kinds = kinds.filter { text[$0.key] != nil }
        if new != runs { runs = new }
        if live.timerText != text { live.timerText = text }
        if live.timerColor != colors { live.timerColor = colors }

        let due = Set(deadlines.filter { $0.value <= up + 0.0005 }.keys)
        let messages = live.messages.filter { m in !due.contains(m.id) && workspace.messages.items.contains { $0.id == m.id } }
        if messages.count != live.messages.count { live.messages = messages }
        let props = live.props.filter { id in !due.contains(id) && workspace.props.items.contains { $0.id == id } }
        if props.count != live.props.count { live.props = props }
        if !due.isEmpty { deadlines = deadlines.filter { !due.contains($0.key) } }
        if let d = deadlines.values.min() { next = min(next, d - up) }

        updateClocks(now, &next)

        if let d = stageDeadline { if d <= up + 0.0005 { clearStage() } else { next = min(next, d - up) } }
        if isFlashing {
            flips.removeAll { $0 <= up + 0.0005 }
            writeStage(flips.count.isMultiple(of: 2) ? stage : "")
            if let f = flips.first { next = min(next, f - up) } else { isFlashing = false }
        }
        schedule(next)
    }
    private func updateClocks(_ now: Date, _ next: inout Double) {
        let templates = live.messages.compactMap { m in workspace.messages.items.first { $0.id == m.id }?.template }
        let seconds = templates.contains { Template.parts($0).contains(.clockSeconds) }
        let minutes = templates.contains { t in Template.parts(t).contains { $0 == .clock || $0 == .date } }
            || live.props.contains { id in workspace.props.items.first { $0.id == id }.map { PropArt.showsClock($0.slide) } ?? false }
        guard seconds || minutes else { return }
        var list = live.messages
        for (i, m) in list.enumerated() {
            guard let t = workspace.messages.items.first(where: { $0.id == m.id })?.template else { continue }
            list[i].tokens.merge(clockTokens(t)) { $1 }
        }
        if list != live.messages { live.messages = list }
        // The plain clock is filled in while drawing, so outputs only need a nudge when the minute changes.
        let shown = Template.clock.string(from: now)
        if minutes, shown != clockText { if !clockText.isEmpty { live.objectWillChange.send() }; clockText = shown }
        let t = now.timeIntervalSinceReferenceDate, unit = seconds ? 1.0 : 60.0
        next = min(next, unit - t.truncatingRemainder(dividingBy: unit) + 0.002)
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
