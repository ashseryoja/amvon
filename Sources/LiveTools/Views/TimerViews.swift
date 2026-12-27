import SwiftUI
import Core
import Render
import ProFormat

enum TimeOfDay {
    /// "10:00", "10:00:30", "7:30 pm", "19".
    static func parse(_ s: String) -> Double? {
        var s = s.trimmingCharacters(in: .whitespaces).lowercased().replacingOccurrences(of: ".", with: ""), half = 0
        for (suffix, h) in [("am", 1), ("pm", 2)] where s.hasSuffix(suffix) { s = String(s.dropLast(2)).trimmingCharacters(in: .whitespaces); half = h }
        let p = s.split(separator: ":", omittingEmptySubsequences: false).map { Int($0) }
        guard (1...3).contains(p.count), !p.contains(nil) else { return nil }
        var h = p[0]!; let m = p.count > 1 ? p[1]! : 0, sec = p.count > 2 ? p[2]! : 0
        guard (0..<60).contains(m), (0..<60).contains(sec), half == 0 ? (0...24).contains(h) : (1...12).contains(h) else { return nil }
        if half > 0 { h = h % 12 + (half == 2 ? 12 : 0) }
        let t = h * 3600 + m * 60 + sec
        return t <= 86400 ? Double(t % 86400) : nil
    }
    static func text(_ s: Double) -> String { let t = Int(s) %% 86400; return String(format: t % 60 == 0 ? "%02d:%02d" : "%02d:%02d:%02d", t / 3600, t / 60 % 60, t % 60) }
}
extension TimerSpec {
    var summary: String {
        switch kind {
        case .countdown(let s): "Countdown from \(Lengths.text(s))"
        case .until(let s): "Until \(TimeOfDay.text(s))"
        case .elapsed(let from, let to): "Counts up" + (from == 0 ? "" : " from \(Lengths.text(from))") + (to.map { " to \(Lengths.text($0))" } ?? "")
        }
    }
}

struct TimersPanel: View {
    let tools: LiveTools
    @ObservedObject private var store: Store<TimerSpec>
    @ObservedObject private var engine: LiveEngine
    init(_ t: LiveTools) { tools = t; store = t.context.workspace.timers; engine = t.engine }
    var body: some View {
        VStack(spacing: 0) {
            PanelHeader("Timers") {
                if store.items.count > 1 {
                    IconButton("play", "Start all timers") { engine.allTimers(.start) }.disabled(store.items.allSatisfy { engine.run($0.id).phase == .running })
                    IconButton("pause", "Stop all timers") { engine.allTimers(.stop) }.disabled(!store.items.contains { engine.run($0.id).phase == .running })
                    IconButton("arrow.counterclockwise", "Reset all timers") { engine.allTimers(.reset) }.disabled(engine.runs.isEmpty)
                }
                IconButton("plus", "Add timer") { tools.router.edit(.timers, tools.addTimer().uuidString) }
            }
            if store.items.isEmpty { EmptyState("timer", "No timers yet", hint: "Count down to the start, or time a talk.") { Button("Add timer") { tools.router.edit(.timers, tools.addTimer().uuidString) }.buttonStyle(.ds(.primary)) } }
            else {
                ScrollView { LazyVStack(spacing: DS.Space.m) { ForEach(store.items) { t in TimerCard(tools: tools, live: tools.context.live, spec: t, run: engine.run(t.id)).reorderable("timer", t.id.uuidString) { id in UUID(uuidString: id).map { store.move($0, before: t.id) } } } }.padding(DS.Space.m) }
            }
        }
    }
}
struct TimerCard: View {
    let tools: LiveTools; @ObservedObject var live: LiveState; let spec: TimerSpec, run: TimerRun
    var body: some View {
        let id = spec.id, text = live.timerText[id] ?? "", on = run.phase == .running
        VStack(alignment: .leading, spacing: DS.Space.s) {
            HStack(spacing: DS.Space.xs) {
                Text(spec.name).font(DS.strong).lineLimit(1); Spacer(minLength: DS.Space.s)
                Text(spec.summary).font(DS.caption).foregroundStyle(DS.ink3).lineLimit(1)
            }
            HStack(spacing: DS.Space.xs) {
                Text(text.isEmpty ? "–:––" : text).font(DS.digits(30)).lineLimit(1).minimumScaleFactor(0.5).foregroundStyle(live.timerColor[id]?.ui ?? (text.isEmpty || run.phase == .idle ? DS.ink2 : DS.ink))
                Spacer(minLength: DS.Space.s)
                if run.phase != .idle {
                    IconButton("gobackward.60", "One minute less") { tools.engine.adjust(id, by: -60) }
                    IconButton("goforward.60", "One minute more") { tools.engine.adjust(id, by: 60) }
                }
                IconButton(on ? "pause.fill" : "play.fill", on ? "Stop \(spec.name)" : "Start \(spec.name)", active: on) { tools.engine.timer(id, on ? .stop : .start) }
                IconButton("arrow.counterclockwise", "Reset \(spec.name)") { tools.engine.timer(id, .reset) }.disabled(run.phase == .idle && run.shift == 0)
            }
        }.padding(.horizontal, DS.Space.l).padding(.vertical, DS.Space.m).dsCard().contentShape(.rect)
            .contextMenu {
                Button("Edit…") { tools.router.edit(.timers, id.uuidString) }; Button("Duplicate") { tools.duplicate(.timers, id.uuidString) }
                Divider(); Button("Delete…") { tools.router.deleting = .init(section: .timers, id: id.uuidString) }
            }
    }
}

struct TimerEditor: View {
    let tools: LiveTools
    @ObservedObject var settings: LiveToolsSettings
    @ObservedObject var live: LiveState
    @ObservedObject var engine: LiveEngine
    @Binding var spec: TimerSpec
    private enum Sort: Hashable { case countdown, until, elapsed }
    private var sort: Binding<Sort> {
        let now: Sort = switch spec.kind { case .countdown: .countdown; case .until: .until; case .elapsed: .elapsed }
        return Binding(get: { now }, set: { n in
            guard n != now else { return }
            switch n {
            case .countdown: spec.kind = .countdown(seconds: settings.config.defaults.timerSeconds)
            case .until: spec.kind = .until(secondsFromMidnight: 10 * 3600)
            case .elapsed: spec.kind = .elapsed(from: 0, to: nil)
            }
        })
    }
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.m) {
            Text(live.timerText[spec.id].flatMap { $0.isEmpty ? nil : $0 } ?? "–:––").font(DS.digits(56)).lineLimit(1).minimumScaleFactor(0.4).foregroundStyle(live.timerColor[spec.id]?.ui ?? DS.ink).frame(maxWidth: .infinity).padding(.top, DS.Space.l).accessibilityLabel("Now")
            HStack(spacing: DS.Space.s) {
                let on = engine.run(spec.id).phase == .running
                IconButton(on ? "pause.fill" : "play.fill", on ? "Stop" : "Start", active: on) { engine.timer(spec.id, on ? .stop : .start) }
                IconButton("arrow.counterclockwise", "Reset") { engine.timer(spec.id, .reset) }.disabled(engine.runs[spec.id] == nil)
            }.frame(maxWidth: .infinity).padding(.bottom, DS.Space.l)
            Field("Name") { TextField("Name", text: $spec.name).dsField().frame(width: 260) }
            Field("Type") { Segments(sort, [.init(.countdown, "Countdown"), .init(.until, "Time of day"), .init(.elapsed, "Count up")]) }
            switch spec.kind {
            case .countdown(let s): Field("Length") { LengthField("Length", Binding(get: { s }, set: { spec.kind = .countdown(seconds: $0) })) }
            case .until(let s): Field("Counts to") { ParsedField("Time of day", value: Binding(get: { s }, set: { spec.kind = .until(secondsFromMidnight: $0) }), prompt: "10:00", text: TimeOfDay.text, parse: TimeOfDay.parse) }
            case .elapsed(let from, let to):
                Field("Starts at") { LengthField("Starts at", Binding(get: { from }, set: { spec.kind = .elapsed(from: $0, to: to) })) }
                OptionalLength("Has an end", Binding(get: { to }, set: { spec.kind = .elapsed(from: from, to: $0.map { max($0, from + 1) }) }), suggested: from + 1800)
            }
            if hasEnd { Toggle("Keep counting past the end", isOn: $spec.allowsOverrun).toggleStyle(.ds).frame(minHeight: DS.Height.control) }
            SectionLabel("Display").padding(.top, DS.Space.l)
            TimerStyleFields(style: Binding(get: { settings.style(spec.id) }, set: { settings.setStyle($0, for: spec.id) }), hasEnd: hasEnd, overruns: spec.allowsOverrun)
        }.editorPage()
    }
    private var hasEnd: Bool { if case .elapsed(_, nil) = spec.kind { false } else { true } }
}
struct TimerStyleFields: View {
    @Binding var style: TimerStyle
    var hasEnd = true, overruns = true
    var body: some View {
        Field("Format") { Choice("Format", current: style.format.title) { ForEach(TimerFormat.allCases, id: \.self) { f in Tick(f.title, f == style.format) { style.format = f } } }.frame(width: 260) }
        if hasEnd {
            ForEach(style.warnings.indices, id: \.self) { i in
                Field(i == 0 ? "Change colour" : "Then") {
                    HStack(spacing: DS.Space.m) {
                        Text("at").foregroundStyle(DS.ink3)
                        LengthField("Time left", at(i).seconds); ColorDot("Colour", at(i).color)
                        IconButton("minus", "Remove this colour change") { style.warnings.remove(at: i) }
                    }
                }
            }
            if style.warnings.count < 4 { Button { let last = style.warnings.map(\.seconds).min() ?? 120; style.warnings.append(.init(seconds: (last / 2).rounded(), color: .timerOverrun)) } label: { Label("Add colour change", systemImage: "plus") }.buttonStyle(.ds()) }
            if overruns {
                Field("Past the end") {
                    HStack(spacing: DS.Space.m) {
                        if let c = style.overrunColor { ColorDot("Colour past the end", Binding(get: { c }, set: { style.overrunColor = $0 })) }
                        Switch("Colour past the end", Binding(get: { style.overrunColor != nil }, set: { style.overrunColor = $0 ? .timerOverrun : nil }))
                    }
                }
            }
        }
    }
    private func at(_ i: Int) -> Binding<TimerStyle.Warning> { Binding(get: { style.warnings.indices.contains(i) ? style.warnings[i] : .init(seconds: 0, color: .white) }, set: { if style.warnings.indices.contains(i) { style.warnings[i] = $0 } }) }
}
