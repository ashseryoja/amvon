import AppKit
import SwiftUI
import Core
import ProFormat
import Render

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
            SideList("Screens") {
                IconMenu("plus", "Add a screen") { Button("Audience screen") { model.screen = model.addScreen(isStage: false) }; Button("Stage screen") { model.screen = model.addScreen(isStage: true) } }
            } rows: {
                rows("Audience", store.items.filter { !$0.isStage })
                rows("Stage", store.items.filter(\.isStage)).padding(.top, DS.Space.l)
            }
            Hairline(vertical: true)
            if let s = selected { ScreenDetail(model: model, outputs: outputs, live: live, screen: store.binding(s), delete: { deleting = s }).id(s.id) }
            else { EmptyState("display", "No screens yet", hint: "An audience screen shows slides and media. A stage screen helps the people on stage.") { Button("Add audience screen") { model.screen = model.addScreen(isStage: false) }.buttonStyle(.ds(.primary)) } }
        }
        .onAppear { outputs.apply() }
        .alert("Delete “\(deleting?.name ?? "")”?", isPresented: Binding(get: { deleting != nil }, set: { if !$0 { deleting = nil } })) {
            Button("Cancel", role: .cancel) {}; Button("Delete", role: .destructive) { if let d = deleting { model.deleteScreen(d.id) } }
        } message: { Text("Looks lose their settings for this screen. This cannot be undone.") }
    }
    @ViewBuilder private func rows(_ title: String, _ list: [ScreenSpec]) -> some View {
        if !list.isEmpty {
            VStack(alignment: .leading, spacing: 2) {
                SectionLabel(title).padding(.horizontal, DS.Space.m).padding(.bottom, 2)
                ForEach(list) { s in
                    let shown = outputs.plan.items.contains { $0.key.screen == s.id }, wrong = outputs.check.problems.contains { $0.key.screen == s.id }
                    SideRow(s.name, selected: s.id == selected?.id) { model.screen = s.id } trailing: {
                        if shown { Circle().fill(DS.live).frame(width: 7, height: 7).help("On air") } else if wrong { Image(systemName: "exclamationmark.circle").font(DS.small).foregroundStyle(DS.ink3).help(outputs.check.problems.first { $0.key.screen == s.id }?.text ?? "") }
                    }.contextMenu {
                        Button("Move up") { store.move(s.id, by: -1) { $0.isStage == s.isStage } }.disabled(s.id == list.first?.id); Button("Move down") { store.move(s.id, by: 1) { $0.isStage == s.isStage } }.disabled(s.id == list.last?.id)
                        Button("Duplicate") { model.screen = model.duplicateScreen(s.id) }; Divider(); Button("Delete…") { deleting = s }
                    }
                }
            }
        }
    }
}

private struct ScreenDetail: View {
    let model: ScreensModel
    @ObservedObject var outputs: OutputController
    @ObservedObject var live: LiveState
    @Binding var screen: ScreenSpec
    let delete: () -> Void
    @State private var output = 0
    private enum Kind: Hashable { case single, mirror, grid, blend }
    private var kind: Kind { switch screen.arrangement { case .single: .single; case .mirror: .mirror; case .grid: .grid; case .edgeBlend: .blend } }
    private var current: Int { min(output, screen.regions.count - 1) }

    var body: some View {
        VStack(spacing: 0) {
            HStack(spacing: DS.Space.s) {
                NameField("Name", screen.name) { screen.name = $0 }.frame(width: 220)
                Chip(screen.isStage ? "Stage" : "Audience"); Spacer()
                Button("Identify displays") { outputs.identify() }.buttonStyle(.ds(.outline)).help("Shows a number on every display for three seconds")
                IconMenu("ellipsis", "More") {
                    Button("Move up") { model.context.workspace.screens.move(screen.id, by: -1) { $0.isStage == screen.isStage } }; Button("Move down") { model.context.workspace.screens.move(screen.id, by: 1) { $0.isStage == screen.isStage } }
                    Button("Duplicate") { model.screen = model.duplicateScreen(screen.id) }; Divider(); Button("Delete…", action: delete)
                }
            }.padding(.horizontal, DS.Space.xl).frame(height: 56)
            ScrollView {
                HStack(alignment: .top, spacing: DS.Space.xxl) {
                    VStack(alignment: .leading, spacing: DS.Space.m) {
                        preview
                        ForEach(outputs.check.problems.filter { $0.key.screen == screen.id }) { p in
                            Notice(p.text, symbol: p.kind == .notAssigned ? "arrow.right.circle" : "exclamationmark.triangle", color: p.kind == .notAssigned ? DS.ink3 : DS.warn) {
                                if case .coversOperator(let d) = p.kind, screen.isStage ? live.stageEnabled : live.audienceEnabled { Button("Cover it…") { outputs.askAgain(d) }.buttonStyle(.ds()) }
                            }
                        }
                    }.frame(minWidth: 300, maxWidth: 460)
                    VStack(alignment: .leading, spacing: DS.Space.s) {
                        SectionLabel("Screen")
                        sizeFields
                        Field("Outputs") { Segments(Binding(get: { kind }, set: arrange), [.init(.single, "One"), .init(.mirror, "Mirror"), .init(.grid, "Grid"), .init(.blend, "Blend")]) }
                        arrangementFields
                        if screen.isStage { stageLayout } else { Field("Background") { ColorDot("Background", $screen.background) } }
                        Field("Test picture") { pattern }
                        VStack(alignment: .leading, spacing: DS.Space.s) { OutputFields(outputs: outputs, screen: $screen, index: $output) }.padding(.top, DS.Space.l)
                    }.frame(width: 312)
                }.padding(.horizontal, DS.Space.xl).padding(.bottom, DS.Space.xl)
            }
        }
    }
    // The picture as it leaves this output: part, corners and colours included.
    @ViewBuilder private var preview: some View {
        if let r = screen.regions.first(where: { $0.index == current }) {
            let item = OutputPlan.Item(key: .init(screen: screen.id, output: r.index), place: .window, title: screen.name, isStage: screen.isStage, region: r.region, size: screen.size, blend: r.blend, target: screen.outputs[r.index])
            SurfacePreview(context: model.context, item: item, pattern: outputs.patterns[screen.id]).aspectRatio(item.aspect, contentMode: .fit)
                .overlay { if item.target.cornersEnabled { CornerHandles(corners: Binding(get: { screen.outputs[r.index].corners }, set: { screen.outputs[r.index].corners = $0 })) } }
                .clipShape(.rect(cornerRadius: DS.Radius.s, style: .continuous)).overlay { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(DS.line2).allowsHitTesting(false) }
                .accessibilityElement(children: .contain).accessibilityLabel("Preview of \(screen.name)")
            if screen.regions.count > 1 { OutputMap(screen: screen, selected: Binding(get: { current }, set: { output = $0 })) }
        }
    }
    private static let sizes: [(String, Double, Double)] = [("Full HD, 1920 × 1080", 1920, 1080), ("4K, 3840 × 2160", 3840, 2160), ("HD, 1280 × 720", 1280, 720), ("1920 × 1200", 1920, 1200), ("4:3, 1024 × 768", 1024, 768), ("Upright, 1080 × 1920", 1080, 1920), ("Square, 1080 × 1080", 1080, 1080)]
    private var sizeFields: some View {
        Field("Size") {
            HStack(spacing: DS.Space.s) {
                NumberField("Width", $screen.size.width, in: 16...16384, width: 60); Times(); NumberField("Height", $screen.size.height, in: 16...16384, width: 60)
                IconMenu("chevron.down", "Common sizes") {
                    ForEach(outputs.displays) { d in Tick("\(d.name), \(Int(d.pixels.width)) × \(Int(d.pixels.height))", screen.size == ProSize(d.pixels.width, d.pixels.height)) { screen.size = ProSize(d.pixels.width, d.pixels.height) } }
                    Divider(); ForEach(Self.sizes, id: \.0) { s in Tick(s.0, screen.size == ProSize(s.1, s.2)) { screen.size = ProSize(s.1, s.2) } }
                }
            }
        }
    }
    private func arrange(_ k: Kind) {
        guard k != kind else { return }
        if k == .mirror, screen.outputs.count < 2 { screen.outputs.append(OutputTarget()) }
        switch k { case .single: screen.rearrange(.single); case .mirror: screen.rearrange(.mirror); case .grid: screen.rearrange(.grid(rows: 1, columns: 2)); case .blend: screen.rearrange(.edgeBlend(overlap: 0.15)) }
        output = 0
    }
    @ViewBuilder private var arrangementFields: some View {
        switch screen.arrangement {
        case .single: EmptyView()
        case .mirror: Field("Copies") { count(max(1, screen.outputs.count), 1...12) { n in resize(n) } }
        case .grid(let r, let c):
            Field("Rows and columns") { HStack(spacing: DS.Space.m) { count(r, 1...8) { screen.rearrange(.grid(rows: $0, columns: c)) }; Times(); count(c, 1...8) { screen.rearrange(.grid(rows: r, columns: $0)) } } }
        case .edgeBlend(let o):
            Field("Projectors") { count(screen.outputCount, 2...8) { n in resize(n) } }
            Field("Overlap") { HStack(spacing: DS.Space.m) { SlimSlider("Overlap", value: Binding(get: { o }, set: { screen.rearrange(.edgeBlend(overlap: ($0 * 100).rounded() / 100)) }), in: 0...0.5).frame(width: 110); Text("\(Int((o * 100).rounded())) %").foregroundStyle(DS.ink3).monospacedDigit().frame(width: 42, alignment: .trailing) } }
        }
    }
    private func resize(_ n: Int) { let one = screen.outputSize; defer { screen.fill(one) }; while screen.outputs.count < n { screen.outputs.append(OutputTarget()) }; if screen.outputs.count > n { screen.outputs.removeLast(screen.outputs.count - n) } }
    private func count(_ v: Int, _ r: ClosedRange<Int>, set: @escaping (Int) -> Void) -> some View {
        HStack(spacing: 0) { IconButton("minus", "Fewer") { set(v - 1) }.disabled(v <= r.lowerBound); Text("\(v)").monospacedDigit().frame(minWidth: 18); IconButton("plus", "More") { set(v + 1) }.disabled(v >= r.upperBound) }
    }
    private var stageLayout: some View {
        let l = model.context.workspace.stageLayouts.items, now = StageCompositor.layout(for: screen.id, in: model.context.workspace)
        return Field("Layout") { HStack(spacing: DS.Space.s) { Choice("Stage layout", current: now.name) { ForEach(l) { x in Tick(x.name, x.id == now.id) { screen.stageLayout = x.id } } }; IconButton("pencil", "Edit layout") { model.layout = now.id; model.section = .stage } } }
    }
    private var pattern: some View {
        let on = outputs.patterns[screen.id]
        return Choice("Test picture", current: on?.title ?? "Off") { Tick("Off", on == nil) { outputs.setPattern(nil, on: screen.id) }; Divider(); ForEach(TestPattern.allCases) { p in Tick(p.title, p == on) { outputs.setPattern(p, on: screen.id) } } }.frame(width: 170)
    }
}

/// Which part of the wall an output is.
private struct OutputMap: View {
    let screen: ScreenSpec
    @Binding var selected: Int
    var body: some View {
        let r = screen.regions
        if screen.arrangement == .mirror { ScrollView(.horizontal) { HStack(spacing: DS.Space.s) { ForEach(r, id: \.index) { x in Button("\(x.index + 1)") { selected = x.index }.buttonStyle(.ds(x.index == selected ? .primary : .outline)).accessibilityLabel("Output \(x.index + 1)") } } }.scrollIndicators(.never) }
        else {
            GeometryReader { g in ForEach(r, id: \.index) { x in part(x.index, CGRect(x: x.region.minX * g.size.width, y: x.region.minY * g.size.height, width: x.region.width * g.size.width, height: x.region.height * g.size.height))
            } }.aspectRatio(screen.size.width / max(screen.size.height, 1), contentMode: .fit).frame(maxHeight: 90)
        }
    }
    private func part(_ n: Int, _ f: CGRect) -> some View {
        let on = n == selected, shape = RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous), w: Double = max(8, f.width - 2), h: Double = max(8, f.height - 2)
        return Button { selected = n } label: {
            ZStack { shape.fill(on ? DS.selected : DS.well); shape.strokeBorder(on ? DS.ink : DS.line2); Text("\(n + 1)").font(DS.small).foregroundStyle(on ? DS.ink : DS.ink3) }.frame(width: w, height: h)
        }.buttonStyle(.plain).offset(x: f.minX, y: f.minY).accessibilityLabel("Output \(n + 1)").accessibilityAddTraits(on ? .isSelected : [])
    }
}

private struct OutputFields: View {
    @ObservedObject var outputs: OutputController
    @Binding var screen: ScreenSpec
    @Binding var index: Int
    @State private var adjusting = false
    private var i: Int { max(0, min(index, screen.regions.count - 1)) }
    private var target: Binding<OutputTarget> { Binding(get: { screen.outputs.indices.contains(i) ? screen.outputs[i] : OutputTarget() }, set: { if screen.outputs.indices.contains(i) { screen.outputs[i] = $0 } }) }
    var body: some View {
        let t = target.wrappedValue
        SectionLabel(screen.regions.count > 1 ? "Output \(i + 1)" : "Output")
        Field("Shown on") {
            Choice("Shown on", current: name(t)) {
                Tick("Nowhere", t.kind == .none) { target.wrappedValue.kind = .none }
                Tick("A window", t.kind == .window) { target.wrappedValue.kind = .window }
                Divider()
                ForEach(Array(outputs.displays.enumerated()), id: \.element.id) { n, d in Tick("\(n + 1). \(d.name), \(d.summary)", t.display(in: outputs.displays)?.id == d.id) { target.wrappedValue.assign(d) } }
            }.frame(width: 200)
        }
        DisclosureGroup(isExpanded: $adjusting) {
            VStack(alignment: .leading, spacing: DS.Space.s) { shape(t); colour(t) }.padding(.top, DS.Space.s)
        } label: { Text("Adjust").font(DS.body).foregroundStyle(DS.ink2).frame(minHeight: DS.Height.control) }.tint(DS.ink3).onAppear { adjusting = t.cornersEnabled || t.delayFrames > 0 || t.alphaKey }
        Text("NDI and Syphon are not offered: they need software from their makers that is not part of Amvon.").font(DS.caption).foregroundStyle(DS.ink4).fixedSize(horizontal: false, vertical: true).padding(.top, DS.Space.m)
    }
    @ViewBuilder private func shape(_ t: OutputTarget) -> some View {
        if case .display = t.kind { Field("Part of the display, %") { HStack(spacing: DS.Space.xs) { part("Left", \.x); part("Top", \.y); part("Width", \.width, 2); part("Height", \.height, 2) } } }
        Field("Move the corners") { HStack(spacing: DS.Space.s) { if t.cornersEnabled { IconButton("arrow.counterclockwise", "Straighten") { target.wrappedValue.corners = Array(repeating: ProSize(0, 0), count: 4) } }; Switch("Move the corners", target.cornersEnabled) } }
        if t.cornersEnabled { Text("Drag the corners in the picture. A test picture helps.").font(DS.caption).foregroundStyle(DS.ink3) }
        Field("Delay") { HStack(spacing: DS.Space.s) { NumberField("Delay in frames", Binding(get: { Double(t.delayFrames) }, set: { target.wrappedValue.delayFrames = Int($0) }), in: 0...60, width: 48); Text("frames").foregroundStyle(DS.ink3) } }
        Field("Send key only") { Switch("Send key only", target.alphaKey) }.help("White where there is a picture, black where there is none, for a keyer")
    }
    @ViewBuilder private func colour(_ t: OutputTarget) -> some View {
        HStack { SectionLabel("Colour"); if t.red != 0 || t.green != 0 || t.blue != 0 || t.gamma != 0 || t.black != 0 { IconButton("arrow.counterclockwise", "Reset colour") { var x = t; x.red = 0; x.green = 0; x.blue = 0; x.gamma = 0; x.black = 0; target.wrappedValue = x } } }.padding(.top, DS.Space.s)
        level("Red", target.red); level("Green", target.green); level("Blue", target.blue); level("Midtones", target.gamma); level("Black level", target.black, 0...1)
    }
    private func name(_ t: OutputTarget) -> String {
        switch t.kind { case .none: "Nowhere"; case .window: "A window"; case .display(_, let n): t.display(in: outputs.displays)?.name ?? "\(n) (not connected)"; case .ndi(let n): "NDI \(n) (not available)"; case .syphon(let n): "Syphon \(n) (not available)" }
    }
    private func part(_ n: String, _ k: WritableKeyPath<ProRect, Double>, _ least: Double = 0) -> some View { NumberField(n, Binding(get: { (target.wrappedValue.frame[keyPath: k] * 1000).rounded() / 10 }, set: { target.wrappedValue.frame[keyPath: k] = $0 / 100 }), in: least...100, width: 42, decimals: 1) }
    private func level(_ n: String, _ v: Binding<Double>, _ r: ClosedRange<Double> = -1...1) -> some View {
        Field(n) { HStack(spacing: DS.Space.m) { SlimSlider(n, value: v, in: r).frame(width: 130); Text(v.wrappedValue.formatted(.number.precision(.fractionLength(2)).sign(strategy: .always(includingZero: false)))).font(DS.small).foregroundStyle(DS.ink3).monospacedDigit().frame(width: 40, alignment: .trailing) } }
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
                    .gesture(DragGesture(minimumDistance: 0, coordinateSpace: .named("corners")).onChanged { move(n, $0.location, g.size) }).accessibilityLabel(["Top left corner", "Top right corner", "Bottom right corner", "Bottom left corner"][n])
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
