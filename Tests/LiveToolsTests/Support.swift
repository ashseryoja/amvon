import AppKit
import Testing
import ProFormat
@testable import Core
@testable import Render
@testable import LiveTools

/// Time that moves only when a test says so.
final class FakeClock: LiveClock {
    var now: Date, uptime = 1000.0, calendar: Calendar
    init(_ iso: String = "2026-03-10T10:00:00", zone: String = "Europe/Moscow") {
        calendar = Calendar(identifier: .gregorian); calendar.timeZone = TimeZone(identifier: zone)!
        now = Self.date(iso, calendar)
    }
    static func date(_ iso: String, _ c: Calendar) -> Date {
        let f = DateFormatter(); f.locale = Locale(identifier: "en_US_POSIX"); f.timeZone = c.timeZone; f.dateFormat = "yyyy-MM-dd'T'HH:mm:ss"
        return f.date(from: iso)!
    }
    /// Both clocks run.
    func pass(_ s: Double) { now += s; uptime += s }
}

@MainActor struct Bench {
    let context: AppContext, clock: FakeClock, tools: LiveTools
    var live: LiveState { context.live }
    var ws: Workspace { context.workspace }
    var engine: LiveEngine { tools.engine }
    init(_ clock: FakeClock = FakeClock(), root: URL? = nil) {
        self.clock = clock
        context = AppContext(workspace: Workspace(root: root ?? FileManager.default.temporaryDirectory.appendingPathComponent("amvon-live-\(UUID())")))
        tools = LiveTools(context, clock: clock, runsByItself: false)
    }
    func add(_ kind: TimerSpec.Kind, overrun: Bool = false, format: TimerFormat = .automatic) -> UUID {
        var t = TimerSpec(name: "Timer \(ws.timers.items.count + 1)", kind: kind); t.allowsOverrun = overrun
        ws.timers.items.append(t)
        var s = TimerStyle(); s.format = format; tools.settings.setStyle(s, for: t.id)
        engine.update()
        return t.id
    }
    func text(_ id: UUID) -> String { live.timerText[id] ?? "none" }
    func pass(_ s: Double) { clock.pass(s); engine.update() }
    func run(_ c: Command) -> Bool { context.commands.run(c) }
    /// A command that leaves a trace: it shows a prop with this name, which is made on the way.
    func sign(_ name: String) -> Command {
        if let p = ws.props.items.first(where: { $0.name == name }) { return .prop(p.id, on: true) }
        ws.props.items.append(PropSpec(name: name, slide: PropArt.text(name, on: ProSize(1920, 1080)).raw.encoded())); return .prop(ws.props.items.last!.id, on: true)
    }
    var signs: [String] { live.props.compactMap { id in ws.props.items.first { $0.id == id }?.name } }
}
