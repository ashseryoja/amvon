import AppKit
import SwiftUI
import Core
import ProFormat
import Render

/// All screens on the left, the chosen one on the right: its outputs as boxes, and below them the settings of the chosen output.
struct ScreenSetupView: View {
    @ObservedObject var model: ScreensModel
    @ObservedObject private var store: Store<ScreenSpec>
    @ObservedObject private var outputs: OutputController
    @ObservedObject private var live: LiveState
    @State private var deleting: ScreenSpec?
    init(model m: ScreensModel) { model = m; store = m.context.workspace.screens; outputs = m.outputs; live = m.context.live }
    private var selected: ScreenSpec? { store[id: model.screen ?? UUID()] ?? store.items.first }

    var body: some View {
        HStack(spacing: 0) {
            VStack(spacing: 0) {
                ScrollView {
                    VStack(alignment: .leading, spacing: DS.Space.l) {
                        group("Audience", isStage: false, $live.audienceEnabled); group("Stage", isStage: true, $live.stageEnabled)
                    }.padding(DS.Space.m)
                }
                Hairline()
                VStack(spacing: DS.Space.xs) {
                    Toggle("Identify displays", isOn: Binding(get: { outputs.isIdentifying }, set: { outputs.keepIdentifying($0) })).toggleStyle(.ds).frame(minHeight: DS.Height.control).help("Shows a number on every display")
                    if let s = selected { TestPictures(outputs: outputs, screen: s) }
                }.padding(.horizontal, DS.Space.xl).padding(.vertical, DS.Space.m)
            }.frame(width: 240)
            Hairline(vertical: true)
            if let s = selected { ScreenDetail(model: model, outputs: outputs, live: live, screen: store.binding(s), delete: { deleting = s }).id(s.id) }
            else { EmptyState("display", "No screens yet", hint: "Add one with the plus beside Audience or Stage: a display, a window or an NDI signal.") }
        }
        .onAppear { outputs.apply() }.onDisappear { outputs.keepIdentifying(false) }
        .alert("Delete “\(deleting?.name ?? "")”?", isPresented: Binding(get: { deleting != nil }, set: { if !$0 { deleting = nil } })) {
            Button("Cancel", role: .cancel) {}; Button("Delete", role: .destructive) { if let d = deleting { model.deleteScreen(d.id) } }
        } message: { Text("Looks lose their settings for this screen. This cannot be undone.") }
    }
    private func group(_ title: String, isStage: Bool, _ on: Binding<Bool>) -> some View {
        let list = store.items.filter { $0.isStage == isStage }
        return VStack(alignment: .leading, spacing: 2) {
            HStack(spacing: DS.Space.m) {
                Switch(on.wrappedValue ? "Turn \(title.lowercased()) off" : "Turn \(title.lowercased()) on", on, leads: true)
                Text(title).font(DS.title).accessibilityAddTraits(.isHeader); if on.wrappedValue { Circle().fill(DS.live).frame(width: 7, height: 7).help("On air") }
                Spacer(minLength: 0); IconMenu("plus", isStage ? "Add a stage screen" : "Add an audience screen") { NewScreenMenu(model: model, displays: outputs.displays, isStage: isStage) }
            }.padding(.horizontal, DS.Space.m).frame(height: 40)
            ForEach(list) { s in ScreenRow(screen: s, outputs: outputs, signals: outputs.signals, selected: s.id == selected?.id) { model.screen = s.id }.contextMenu {
                Button("Move up") { store.move(s.id, by: -1) { $0.isStage == s.isStage } }.disabled(s.id == list.first?.id); Button("Move down") { store.move(s.id, by: 1) { $0.isStage == s.isStage } }.disabled(s.id == list.last?.id)
                Button("Duplicate") { model.screen = model.duplicateScreen(s.id) }; Divider(); Button("Delete…") { deleting = s }
            } }
            if list.isEmpty { Text(isStage ? "Helps the people on stage" : "Shows slides and media").font(DS.small).foregroundStyle(DS.ink3).padding(.horizontal, DS.Space.m).frame(minHeight: DS.Height.row) }
        }
    }
}

/// Everything a new screen can be shown on.
private struct NewScreenMenu: View {
    let model: ScreensModel, displays: [DisplayInfo], isStage: Bool
    private static let sizes = [ProSize(1280, 720), ProSize(1920, 1080), ProSize(3840, 2160)]
    var body: some View {
        Section("Displays") { ForEach(displays) { d in Button("\(d.name), \(d.summary)") { model.addScreen(isStage: isStage, to: .display(d)) } } }
        Section("Network") { Menu("NDI signal") {
            ForEach(SignalFormat.all) { f in Button(f.title) { add(f) } }
            Divider(); Button("Own size…") { add(.usual); model.wantsOwnFormat = model.screen }
        } }
        Section("On this Mac") {
            Menu("Window") { ForEach(Self.sizes, id: \.text) { s in Button(s.text) { model.addScreen(isStage: isStage, to: .window, size: s) } } }
            Menu("Placeholder") { ForEach(Self.sizes, id: \.text) { s in Button(s.text) { model.addScreen(isStage: isStage, to: .nowhere, size: s) } } }
        }
        Section("Several outputs") {
            Button("Mirrored") { model.addScreen(isStage: isStage, to: .nowhere, arrangement: .mirror) }
            Button("Grid") { model.addScreen(isStage: isStage, to: .nowhere, arrangement: .grid(rows: 1, columns: 2)) }
            Button("Edge blend") { model.addScreen(isStage: isStage, to: .nowhere, arrangement: .edgeBlend(overlap: 0.15)) }
        }
    }
    private func add(_ f: SignalFormat) { model.addScreen(isStage: isStage, to: .ndi(f, name: model.freeSignalName())) }
}

private struct ScreenRow: View {
    let screen: ScreenSpec
    @ObservedObject var outputs: OutputController
    @ObservedObject var signals: SignalStates
    let selected: Bool, choose: () -> Void
    var body: some View {
        let shown = outputs.plan.items.contains { $0.key.screen == screen.id }, wrong = outputs.check.problems.first { $0.key.screen == screen.id }
        let receivers = signals.all.filter { $0.key.screen == screen.id }.reduce(0) { $0 + $1.value.receivers }
        Button(action: choose) {
            HStack(spacing: DS.Space.m) {
                VStack(alignment: .leading, spacing: 1) { Text(screen.name).lineLimit(1); Text((screen.outputs.first?.isNDI == true ? "NDI, " : "") + screen.size.text).font(DS.caption).foregroundStyle(DS.ink3).monospacedDigit() }
                Spacer(minLength: 0)
                if receivers > 0 { Text("\(receivers)").font(DS.caption).foregroundStyle(DS.ink3).monospacedDigit().help("Received by \(receivers)").accessibilityLabel("Received by \(receivers)") }
                if shown { Circle().fill(DS.live).frame(width: 7, height: 7).help("On air") } else if let wrong { Image(systemName: "exclamationmark.circle").font(DS.small).foregroundStyle(DS.ink3).help(wrong.text) }
            }.padding(.vertical, 5).dsRow(selected: selected)
        }.buttonStyle(.plain).accessibilityAddTraits(selected ? .isSelected : [])
    }
}
private struct TestPictures: View {
    @ObservedObject var outputs: OutputController
    let screen: ScreenSpec
    var body: some View {
        let on = outputs.patterns[screen.id]
        Choice("Test picture on \(screen.name)", current: on.map { "Test: \($0.title)" } ?? "Test picture") { Tick("Off", on == nil) { outputs.setPattern(nil, on: screen.id) }; Divider(); ForEach(TestPattern.allCases) { p in Tick(p.title, p == on) { outputs.setPattern(p, on: screen.id) } } }
    }
}

private struct ScreenDetail: View {
    @ObservedObject var model: ScreensModel
    @ObservedObject var outputs: OutputController
    @ObservedObject var live: LiveState
    @Binding var screen: ScreenSpec
    let delete: () -> Void
    @State private var output = 0
    private var current: Int { max(0, min(output, screen.regions.count - 1)) }
    private var target: Binding<OutputTarget> { let i = current; return Binding(get: { screen.outputs.indices.contains(i) ? screen.outputs[i] : OutputTarget() }, set: { if screen.outputs.indices.contains(i) { screen.outputs[i] = $0 } }) }

    var body: some View {
        VStack(spacing: 0) {
            HStack(spacing: DS.Space.l) {
                NameField("Name", screen.name) { screen.name = $0 }.frame(width: 220); Text(screen.size.text).font(DS.small).foregroundStyle(DS.ink3).monospacedDigit()
                Spacer(minLength: 0)
                if screen.isStage { stageLayout } else { Text("Background").foregroundStyle(DS.ink2); ColorDot("Background", $screen.background) }
                IconMenu("ellipsis", "More") {
                    Button("Move up") { model.context.workspace.screens.move(screen.id, by: -1) { $0.isStage == screen.isStage } }; Button("Move down") { model.context.workspace.screens.move(screen.id, by: 1) { $0.isStage == screen.isStage } }
                    Button("Duplicate") { model.screen = model.duplicateScreen(screen.id) }; Divider(); Button("Delete…", action: delete)
                }
            }.font(DS.body).padding(.horizontal, DS.Space.xl).frame(height: 56)
            Hairline()
            ArrangementBar(screen: $screen, output: $output).padding(.horizontal, DS.Space.xl).frame(height: 48)
            OutputWall(context: model.context, outputs: outputs, screen: $screen, selected: Binding(get: { current }, set: { output = $0 }), movesCorners: model.tab == .corners).frame(minHeight: 170, maxHeight: .infinity).padding(.horizontal, DS.Space.xl).padding(.bottom, DS.Space.l)
            Hairline()
            VStack(spacing: 0) {
                HStack(spacing: DS.Space.l) {
                    Text(target.wrappedValue.title(in: outputs.displays)).font(DS.title).lineLimit(1).truncationMode(.middle); Spacer(minLength: 0)
                    Segments($model.tab, OutputTab.allCases.map { .init($0, $0.title) }).fixedSize()
                }.padding(.horizontal, DS.Space.xl).frame(height: 52)
                ScrollView {
                    VStack(alignment: .leading, spacing: DS.Space.m) {
                        ForEach(outputs.check.problems.filter { $0.key.screen == screen.id && $0.key.output == current }) { p in notice(p) }
                        switch model.tab {
                        case .hardware: HardwareTab(model: model, outputs: outputs, live: live, screen: $screen, target: target, index: current)
                        case .colour: ColourTab(target: target)
                        case .corners: CornersTab(target: target, size: screen.outputSize)
                        case .alpha: AlphaTab(target: target)
                        }
                    }.padding(.horizontal, DS.Space.xl).padding(.bottom, DS.Space.xl)
                }
            }.frame(height: 292)
        }
    }
    private func notice(_ p: OutputPlan.Problem) -> some View {
        Notice(p.text, symbol: p.kind == .notAssigned ? "arrow.down.circle" : "exclamationmark.triangle", color: p.kind == .notAssigned ? DS.ink3 : DS.warn) {
            if case .coversOperator(let d) = p.kind, screen.isStage ? live.stageEnabled : live.audienceEnabled { Button("Cover it…") { outputs.askAgain(d) }.buttonStyle(.ds()) }
            if p.kind == .needsNDI { Button("Get NDI Tools…") { NSWorkspace.shared.open(NDILibrary.download) }.buttonStyle(.ds(.outline)).help("Opens ndi.video in your browser") }
        }
    }
    private var stageLayout: some View {
        let l = model.context.workspace.stageLayouts.items, now = StageCompositor.layout(for: screen.id, in: model.context.workspace)
        return HStack(spacing: DS.Space.s) { Text("Layout").foregroundStyle(DS.ink2).fixedSize(); Choice("Stage layout", current: now.name) { ForEach(l) { x in Tick(x.name, x.id == now.id) { screen.stageLayout = x.id } } }.frame(width: 170); IconButton("pencil", "Edit layout") { model.layout = now.id; model.section = .stage } }
    }
}

/// One output, or how several of them share the picture.
private struct ArrangementBar: View {
    @Binding var screen: ScreenSpec
    @Binding var output: Int
    private enum Kind: CaseIterable { case single, mirror, grid, blend
        var title: String { switch self { case .single: "One output"; case .mirror: "Mirrored"; case .grid: "Grid"; case .blend: "Edge blend" } } }
    private var kind: Kind { switch screen.arrangement { case .single: .single; case .mirror: .mirror; case .grid: .grid; case .edgeBlend: .blend } }
    var body: some View {
        HStack(spacing: DS.Space.l) {
            Choice("Arrangement", current: kind.title) { ForEach(Kind.allCases, id: \.self) { k in Tick(k.title, k == kind) { arrange(k) } } }.frame(width: 160)
            fields; Spacer(minLength: 0)
        }.font(DS.body)
    }
    @ViewBuilder private var fields: some View {
        switch screen.arrangement {
        case .single: EmptyView()
        case .mirror: caption("Outputs"); count(max(1, screen.outputs.count), 1...12, resize)
        case .grid(let r, let c):
            caption("Columns"); count(c, 1...8) { screen.rearrange(.grid(rows: r, columns: $0)) }
            caption("Rows"); count(r, 1...8) { screen.rearrange(.grid(rows: $0, columns: c)) }
        case .edgeBlend(let o):
            caption("Projectors"); count(screen.outputCount, 2...8, resize)
            caption("Overlap"); SlimSlider("Overlap", value: Binding(get: { o }, set: { screen.rearrange(.edgeBlend(overlap: ($0 * 100).rounded() / 100)) }), in: 0...0.5).frame(width: 110); Text("\(Int((o * 100).rounded())) %").foregroundStyle(DS.ink3).monospacedDigit()
        }
    }
    private func caption(_ t: String) -> some View { Text(t).foregroundStyle(DS.ink2) }
    private func arrange(_ k: Kind) {
        guard k != kind else { return }
        if k == .mirror, screen.outputs.count < 2 { screen.outputs.append(OutputTarget()) }
        switch k { case .single: screen.rearrange(.single); case .mirror: screen.rearrange(.mirror); case .grid: screen.rearrange(.grid(rows: 1, columns: 2)); case .blend: screen.rearrange(.edgeBlend(overlap: 0.15)) }
        output = 0
    }
    private func resize(_ n: Int) { let one = screen.outputSize; defer { screen.fill(one) }; while screen.outputs.count < n { screen.outputs.append(OutputTarget()) }; if screen.outputs.count > n { screen.outputs.removeLast(screen.outputs.count - n) } }
    private func count(_ v: Int, _ r: ClosedRange<Int>, _ set: @escaping (Int) -> Void) -> some View {
        HStack(spacing: 0) { IconButton("minus", "Fewer") { set(v - 1) }.disabled(v <= r.lowerBound); Text("\(v)").monospacedDigit().frame(minWidth: 18); IconButton("plus", "More") { set(v + 1) }.disabled(v >= r.upperBound) }
    }
}

/// The outputs of a screen as boxes that show what leaves them: part, corners and colours included.
private struct OutputWall: View {
    let context: AppContext
    @ObservedObject var outputs: OutputController
    @Binding var screen: ScreenSpec
    @Binding var selected: Int
    let movesCorners: Bool
    var body: some View {
        GeometryReader { g in
            let r = screen.regions, f = Self.frames(screen, in: g.size)
            ForEach(r, id: \.index) { x in box(x.index, x.region, x.blend, alone: r.count == 1, draws: r.count <= 4).frame(width: f[x.index].width, height: f[x.index].height).offset(x: f[x.index].minX, y: f[x.index].minY).zIndex(x.index == selected ? 1 : 0) }
        }
    }
    private func box(_ n: Int, _ region: CGRect, _ blend: OutputPlan.Blend, alone: Bool, draws: Bool) -> some View {
        let t = screen.outputs[n], on = n == selected && !alone, shape = RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous), name = t.title(in: outputs.displays)
        let item = OutputPlan.Item(key: .init(screen: screen.id, output: n), place: .window, title: screen.name, isStage: screen.isStage, region: region, size: screen.size, blend: blend, target: t)
        return ZStack(alignment: .bottomLeading) {
            shape.fill(.black)
            if draws { SurfacePreview(context: context, item: item, pattern: outputs.patterns[screen.id]).allowsHitTesting(false) }
            if movesCorners, n == selected, t.cornersEnabled { CornerHandles(corners: Binding(get: { screen.outputs[n].corners }, set: { screen.outputs[n].corners = $0 })) }
            Text(alone ? name : "\(n + 1). \(name)").font(DS.caption).foregroundStyle(DS.ink2).lineLimit(1).padding(.horizontal, DS.Space.m).frame(height: DS.Height.chip).background(.black.opacity(0.6), in: .capsule).padding(DS.Space.s).allowsHitTesting(false)
        }.clipShape(shape).overlay { shape.strokeBorder(on ? DS.ink : DS.line2, lineWidth: on ? 1.5 : 1).allowsHitTesting(false) }.contentShape(.rect).simultaneousGesture(TapGesture().onEnded { selected = n })
            .accessibilityElement(children: .contain).accessibilityLabel("Output \(n + 1), \(name)").accessibilityAddTraits(on ? [.isButton, .isSelected] : .isButton).accessibilityAction { selected = n }
    }
    /// Copies stand side by side, parts of one picture where they belong in it.
    static func frames(_ s: ScreenSpec, in room: CGSize) -> [CGRect] {
        let r = s.regions, gap = 8.0, a = s.size.width / max(s.size.height, 1)
        func fit(_ w: Double, _ h: Double) -> CGSize { let k = min(w / a, h); return CGSize(width: max(k * a, 1), height: max(k, 1)) }
        if s.arrangement == .mirror, r.count > 1 {
            let n = r.count, best = (1...n).map { c -> (Int, CGSize) in let rows = (n + c - 1) / c; return (c, fit((room.width - Double(c - 1) * gap) / Double(c), (room.height - Double(rows - 1) * gap) / Double(rows))) }.max { $0.1.width < $1.1.width }!
            let c = best.0, b = best.1, rows = (n + c - 1) / c, left = (room.width - Double(c) * b.width - Double(c - 1) * gap) / 2, top = (room.height - Double(rows) * b.height - Double(rows - 1) * gap) / 2
            return (0..<n).map { CGRect(x: left + Double($0 % c) * (b.width + gap), y: top + Double($0 / c) * (b.height + gap), width: b.width, height: b.height) }
        }
        let w = fit(room.width, room.height), left = (room.width - w.width) / 2, top = (room.height - w.height) / 2, space = s.arrangement == .single ? 0.0 : 2
        return r.map { CGRect(x: left + $0.region.minX * w.width, y: top + $0.region.minY * w.height, width: max($0.region.width * w.width - space, 1), height: max($0.region.height * w.height - space, 1)) }
    }
}

extension OutputTarget {
    func title(in displays: [DisplayInfo]) -> String {
        switch kind { case .none: "No output"; case .window: "Window"; case .display(_, let n): display(in: displays)?.name ?? "\(n) (not connected)"; case .ndi(let n): "NDI \(n)"; case .syphon(let n): "Syphon \(n) (not available)" }
    }
}

/// Four corners to drag. Their positions are offsets from the straight picture.
private struct CornerHandles: View {
    @Binding var corners: [ProSize]
    var body: some View {
        GeometryReader { g in
            let p = points(g.size)
            Path { $0.addLines(p); $0.closeSubpath() }.stroke(DS.line3, lineWidth: 1).allowsHitTesting(false)
            ForEach(0..<4, id: \.self) { n in
                Circle().fill(.white).overlay { Circle().strokeBorder(.black.opacity(0.5)) }.frame(width: 14, height: 14).padding(8).contentShape(.circle)
                    .position(x: min(max(p[n].x, 7), g.size.width - 7), y: min(max(p[n].y, 7), g.size.height - 7))
                    .gesture(DragGesture(minimumDistance: 0, coordinateSpace: .named("corners")).onChanged { move(n, $0.location, g.size) }).accessibilityLabel(CornersTab.names[n] + " corner")
            }
        }.coordinateSpace(.named("corners"))
    }
    private var all: [ProSize] { corners.count == 4 ? corners : Array(repeating: ProSize(0, 0), count: 4) }
    private func isRight(_ n: Int) -> Bool { n == 1 || n == 2 }
    private func points(_ s: CGSize) -> [CGPoint] {
        let c = all
        return (0..<4).map { n in CGPoint(x: ((isRight(n) ? 1 : 0) + c[n].width) * s.width, y: ((n > 1 ? 1 : 0) + c[n].height) * s.height) }
    }
    /// Each corner stays in its own quarter, so the picture can never fold over.
    private func move(_ n: Int, _ p: CGPoint, _ s: CGSize) {
        let x: Double = p.x / max(s.width, 1) - (isRight(n) ? 1 : 0), y: Double = p.y / max(s.height, 1) - (n > 1 ? 1 : 0)
        var c = all
        c[n] = ProSize(isRight(n) ? min(max(x, -0.45), 0) : min(max(x, 0), 0.45), n > 1 ? min(max(y, -0.45), 0) : min(max(y, 0), 0.45))
        corners = c
    }
}

/// One output, drawn the way its window draws it.
struct SurfacePreview: NSViewRepresentable {
    let context: AppContext, item: OutputPlan.Item, pattern: TestPattern?
    func makeNSView(context c: Context) -> LiveOutputView { LiveOutputView(context: context, item: item) }
    func updateNSView(_ v: LiveOutputView, context c: Context) { v.update(item); if v.pattern != pattern { v.pattern = pattern } }
}
