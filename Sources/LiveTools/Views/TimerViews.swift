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
    var hasEnd: Bool { if case .elapsed(_, nil) = kind { false } else { true } }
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
    @ObservedObject private var router: Router
    @ObservedObject private var store: Store<TimerSpec>
    @ObservedObject private var engine: LiveEngine
    @State private var isAdding = false
    init(_ t: LiveTools) { tools = t; router = t.router; store = t.context.workspace.timers; engine = t.engine }
    var body: some View {
        if router.isEditingLook { TimerLookEditor(tools) } else { list }
    }
    private var list: some View {
        VStack(spacing: 0) {
            PanelHeader("Timers") {
                if store.items.count > 1 {
                    IconButton("play", "Start all timers") { engine.allTimers(.start) }.disabled(store.items.allSatisfy { engine.run($0.id).phase == .running })
                    IconButton("pause", "Stop all timers") { engine.allTimers(.stop) }.disabled(!store.items.contains { engine.run($0.id).phase == .running })
                    IconButton("arrow.counterclockwise", "Reset all timers") { engine.allTimers(.reset) }.disabled(engine.runs.isEmpty)
                }
                IconButton("textformat", "How timers look on the screen") { router.isEditingLook = true }
                IconButton("plus", "Add timer") { isAdding = true }.popover(isPresented: $isAdding, arrowEdge: .bottom) { NewTimer(tools: tools) { isAdding = false } }
            }
            if store.items.isEmpty { EmptyState("timer", "No timers yet", hint: "Add one, then click it to show it on the screen.") { Button("Add timer") { isAdding = true }.buttonStyle(.ds(.primary)) } }
            else {
                ScrollView { LazyVStack(spacing: DS.Space.m) { let ids = store.items.map(\.key); ForEach(store.items) { t in TimerCard(tools, t, engine.run(t.id)).reorderable(Router.Section.timers.kind, t.key, among: ids, gap: DS.Space.m) { tools.move(.timers, $0, before: $1) } } }.padding(DS.Space.m) }
            }
        }
    }
}
/// A few fields and a button: what a new timer counts.
struct NewTimer: View {
    let tools: LiveTools, done: () -> Void
    @State private var spec: TimerSpec
    init(tools: LiveTools, done: @escaping () -> Void) { self.tools = tools; self.done = done; _spec = State(initialValue: tools.newTimer()) }
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.m) {
            Text("New timer").font(DS.title).padding(.bottom, DS.Space.xs)
            TimerFields(settings: tools.settings, spec: $spec).environment(\.takesTypingAtOnce, true)
            HStack(spacing: DS.Space.m) {
                Spacer(); Button("Cancel", action: done).buttonStyle(.ds()).keyboardShortcut(.cancelAction)
                Button("Add") { tools.addTimer(spec); done() }.buttonStyle(.ds(.primary)).keyboardShortcut(.defaultAction)
            }.padding(.top, DS.Space.s)
        }.padding(DS.Space.l).frame(width: 384).background(DS.panel).foregroundStyle(DS.ink)
    }
}
/// Click the card to show the timer on the screen; the buttons on it run it.
struct TimerCard: View {
    private struct Face: Equatable { var text: String, color: ProColor?, isShown: Bool }
    let tools: LiveTools, spec: TimerSpec, run: TimerRun
    @StateObject private var face: Part<Face>
    @State private var isEditing = false
    init(_ t: LiveTools, _ s: TimerSpec, _ r: TimerRun) {
        tools = t; spec = s; run = r; let id = s.id
        _face = StateObject(wrappedValue: Part(t.context.live) { Face(text: $0.timerText[id] ?? "", color: $0.timerColor[id], isShown: $0.shownTimer?.id == id) })
    }
    var body: some View {
        let id = spec.id, text = face.value.text, on = run.phase == .running, shown = face.value.isShown
        ZStack {
            Button { show(!shown) } label: { Color.clear.contentShape(.rect) }.buttonStyle(.plain).help(shown ? "Hide \(spec.name) from the screen" : "Show \(spec.name) on the screen").accessibilityLabel(spec.name).accessibilityValue(shown ? "On the screen" : "Not on the screen")
            VStack(alignment: .leading, spacing: DS.Space.s) {
                HStack(spacing: DS.Space.xs) {
                    Text(spec.name).font(DS.strong).lineLimit(1).allowsHitTesting(false); Spacer(minLength: DS.Space.s)
                    Button { isEditing = true } label: { Text(spec.summary).font(DS.caption).foregroundStyle(DS.ink3).lineLimit(1).contentShape(.rect) }.buttonStyle(.plain).help("Change the time").accessibilityLabel("Change \(spec.name)").accessibilityValue(spec.summary)
                        .popover(isPresented: $isEditing, arrowEdge: .bottom) { TimerFields(settings: tools.settings, spec: tools.context.workspace.timers.binding(spec, "Change timer", tools.context.undo)).padding(DS.Space.l).frame(width: 384).background(DS.panel).foregroundStyle(DS.ink) }
                }
                HStack(spacing: DS.Space.xs) {
                    Text(text.isEmpty ? "–:––" : text).font(DS.digits(30)).lineLimit(1).minimumScaleFactor(0.5).foregroundStyle(face.value.color?.ui ?? (text.isEmpty || run.phase == .idle ? DS.ink2 : DS.ink)).allowsHitTesting(false)
                    Spacer(minLength: DS.Space.s)
                    if run.phase != .idle {
                        IconButton("gobackward.60", "One minute less") { tools.engine.adjust(id, by: -60) }
                        IconButton("goforward.60", "One minute more") { tools.engine.adjust(id, by: 60) }
                    }
                    IconButton(on ? "pause.fill" : "play.fill", on ? "Stop \(spec.name)" : "Start \(spec.name)", active: on) { tools.engine.timer(id, on ? .stop : .start) }
                    IconButton("arrow.counterclockwise", "Reset \(spec.name)") { tools.engine.timer(id, .reset) }.disabled(run.phase == .idle && run.shift == 0)
                }
            }.padding(.horizontal, DS.Space.l).padding(.vertical, DS.Space.m)
        }.fixedSize(horizontal: false, vertical: true).dsCard(live: shown).contentShape(.rect)
            .contextMenu {
                Button(shown ? "Hide from the screen" : "Show on the screen") { show(!shown) }; Divider()
                Button("Edit…") { tools.router.edit(.timers, id.uuidString) }; Button("Duplicate") { tools.duplicate(.timers, id.uuidString) }
                Divider(); Button("Delete…") { tools.router.deleting = .init(section: .timers, id: id.uuidString) }
            }
    }
    private func show(_ on: Bool) { tools.context.commands.run(.showTimer(spec.id, on: on)) }
}

/// How timers look on the screen: a picture of it, and everything that can be changed. A timer on the screen follows at once.
struct TimerLookEditor: View {
    let tools: LiveTools
    @ObservedObject private var settings: LiveToolsSettings
    @StateObject private var isShown: Part<Bool>
    @State private var selected: String?
    init(_ t: LiveTools) { tools = t; settings = t.settings; _isShown = StateObject(wrappedValue: Part(t.context.live) { $0.shownTimer != nil }) }
    var body: some View {
        let digits = TimerMath.text(300, settings.config.defaults.timerStyle.format, countsDown: true)
        let slide = Binding(get: { TimerArt.shown(TimerArt.slide(settings.config.timerLook, on: PropArt.canvas(tools.context)), digits) }, set: { settings.edit("Change timer look", \.timerLook.slide, as: "slide", to: $0.raw.encoded()) })
        let list = slide.wrappedValue.elements, i = list.firstIndex { $0.id == selected } ?? list.firstIndex(where: TimerArt.isTimer)
        VStack(spacing: 0) {
            PanelHeader("Timer look") {
                IconMenu("ellipsis", "More for the look") {
                    if let open = tools.context.editSlide { Button("Open in slide editor") { tools.openLookInEditor(open) }; Divider() }
                    Button("Start over") { tools.context.undo.step { settings.edit("Start the timer look over", \.timerLook, to: TimerLook()) }; selected = nil }.disabled(settings.config.timerLook == TimerLook())
                }
                Button("Done") { tools.router.isEditingLook = false }.buttonStyle(.ds(.primary)).keyboardShortcut(.cancelAction)
            }
            ScrollView {
                VStack(alignment: .leading, spacing: DS.Space.m) {
                    SlideBoxes(slide: slide, selected: $selected, isLive: isShown.value).padding(.bottom, DS.Space.s)
                    if let i { ElementFields(tools: tools, timers: [], size: slide.wrappedValue.size, isTimer: TimerArt.isTimer(list[i]), element: Binding(get: { let l = slide.wrappedValue.elements; return l.indices.contains(i) ? l[i] : list[i] }, set: { if slide.wrappedValue.elements.indices.contains(i) { slide.wrappedValue.elements[i] = $0 } })) }
                    SectionLabel("Time").padding(.top, DS.Space.m)
                    TimerStyleFields(style: settings.binding(\.defaults.timerStyle, "Change timer look"), undo: tools.context.undo, isNarrow: true)
                    SectionLabel("Screen").padding(.top, DS.Space.m)
                    Field("Cover the slides") {
                        HStack(spacing: DS.Space.m) {
                            if slide.wrappedValue.drawsBackground { ColorDot("Background colour", slide.background) }
                            Switch("Cover the slides", Binding(get: { slide.wrappedValue.drawsBackground }, set: { if $0, slide.wrappedValue.background.a == 0 { slide.wrappedValue.background = .black }; slide.wrappedValue.drawsBackground = $0 }))
                        }
                    }
                    SectionLabel("Appears with")
                    TransitionFields(settings.binding(\.timerLook.transition, "Change timer look"))
                }.padding([.horizontal, .bottom], DS.Space.l)
            }
        }
    }
}

/// What a timer counts, the same for a new one and for one that exists.
struct TimerFields: View {
    @ObservedObject var settings: LiveToolsSettings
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
            Field("Name") { NameField("Name", spec.name) { spec.name = $0 }.id(spec.id).frame(maxWidth: 260) }
            Field("Type") { Segments(sort, [.init(.countdown, "Countdown"), .init(.until, "Time of day"), .init(.elapsed, "Count up")]) }
            switch spec.kind {
            case .countdown(let s): Field("Length") { LengthField("Length", Binding(get: { s }, set: { spec.kind = .countdown(seconds: $0) })) }
            case .until(let s): Field("Counts to") { ValueField("Time of day", Binding(get: { s }, set: { spec.kind = .until(secondsFromMidnight: $0) }), prompt: "10:00", width: 90, text: TimeOfDay.text, parse: TimeOfDay.parse) }
            case .elapsed(let from, let to):
                Field("Starts at") { LengthField("Starts at", Binding(get: { from }, set: { spec.kind = .elapsed(from: $0, to: to) })) }
                OptionalLength("Has an end", Binding(get: { to }, set: { spec.kind = .elapsed(from: from, to: $0.map { max($0, from + 1) }) }), suggested: from + 1800)
            }
            if hasEnd { Toggle("Keep counting past the end", isOn: $spec.allowsOverrun).toggleStyle(.ds).frame(minHeight: DS.Height.control) }
        }
    }
    private var hasEnd: Bool { spec.hasEnd }
}
struct TimerEditor: View {
    let tools: LiveTools
    @ObservedObject var settings: LiveToolsSettings
    @ObservedObject var live: LiveState
    @ObservedObject var engine: LiveEngine
    @Binding var spec: TimerSpec
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.m) {
            Text(live.timerText[spec.id].flatMap { $0.isEmpty ? nil : $0 } ?? "–:––").font(DS.digits(56)).lineLimit(1).minimumScaleFactor(0.4).foregroundStyle(live.timerColor[spec.id]?.ui ?? DS.ink).frame(maxWidth: .infinity).padding(.top, DS.Space.l).accessibilityLabel("Now")
            HStack(spacing: DS.Space.s) {
                let on = engine.run(spec.id).phase == .running
                IconButton(on ? "pause.fill" : "play.fill", on ? "Stop" : "Start", active: on) { engine.timer(spec.id, on ? .stop : .start) }
                IconButton("arrow.counterclockwise", "Reset") { engine.timer(spec.id, .reset) }.disabled(engine.runs[spec.id] == nil)
            }.frame(maxWidth: .infinity).padding(.bottom, DS.Space.l)
            TimerFields(settings: settings, spec: $spec)
            SectionLabel("Display").padding(.top, DS.Space.l)
            let own = settings.config.timerStyles[spec.id.uuidString] != nil
            Toggle("Its own format and colours", isOn: Binding(get: { own }, set: { settings.setStyle($0 ? settings.style(spec.id) : nil, for: spec.id) })).toggleStyle(.ds).frame(minHeight: DS.Height.control)
            if own { TimerStyleFields(style: Binding(get: { settings.style(spec.id) }, set: { settings.setStyle($0, for: spec.id) }), undo: tools.context.undo, hasEnd: spec.hasEnd, overruns: spec.allowsOverrun) }
            Button("Change how timers look on the screen…") { tools.router.editLook() }.buttonStyle(.ds(.outline)).padding(.top, DS.Space.s)
        }.editorPage()
    }
}
struct TimerStyleFields: View {
    @Binding var style: TimerStyle
    let undo: UndoHub
    var hasEnd = true, overruns = true, isNarrow = false
    var body: some View {
        Field("Format") { Choice("Format", current: style.format.title) { ForEach(TimerFormat.allCases, id: \.self) { f in Tick(f.title, f == style.format) { style.format = f } } }.frame(width: isNarrow ? 216 : 260) }
        if hasEnd {
            ForEach(style.warnings.indices, id: \.self) { i in
                Field(i == 0 ? "Colour at" : "Then at") {
                    HStack(spacing: DS.Space.m) {
                        LengthField("Time left", at(i).seconds); ColorDot("Colour", at(i).color)
                        IconButton("minus", "Remove this colour change") { undo.step { _ = style.warnings.remove(at: i) } }
                    }
                }
            }
            if style.warnings.count < 4 { Button { let last = style.warnings.map(\.seconds).min() ?? 120; undo.step { style.warnings.append(.init(seconds: (last / 2).rounded(), color: .timerOverrun)) } } label: { Label("Add colour change", systemImage: "plus") }.buttonStyle(.ds()) }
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
