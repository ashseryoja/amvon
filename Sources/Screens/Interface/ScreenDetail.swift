import AppKit
import SwiftUI
import Core
import ProFormat
import Render

/// The chosen screen: its name, how its outputs share the picture, and the settings of one of them.
struct ScreenDetail: View {
    @ObservedObject var model: ScreensModel
    @ObservedObject var outputs: OutputController
    @ObservedObject var live: LiveState
    @Binding var screen: ScreenSpec
    @State private var output = 0
    private var current: Int { max(0, min(output, screen.regions.count - 1)) }
    private var target: Binding<OutputTarget> { let i = current; return Binding(get: { screen.outputs.indices.contains(i) ? screen.outputs[i] : OutputTarget() }, set: { if screen.outputs.indices.contains(i) { screen.outputs[i] = $0 } }) }

    var body: some View {
        VStack(spacing: 0) {
            HStack(spacing: DS.Space.l) {
                NameField("Name", screen.name, width: 220) { model.screens.rename(screen.id, $0) }; Text(screen.size.text).font(DS.small).foregroundStyle(DS.ink3).monospacedDigit()
                Spacer(minLength: 0)
                if screen.isStage { stageLayout } else { Text("Background").foregroundStyle(DS.ink2); ColorDot("Background", $screen.background) }
                IconMenu("ellipsis", "More") {
                    ItemMenu(list: model.screens, item: screen, among: { [isStage = screen.isStage] in $0.isStage == isStage }, duplicate: { model.duplicateScreen($0) }, delete: model.delete)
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

extension OutputTarget {
    func title(in displays: [DisplayInfo]) -> String {
        switch kind { case .none: "No output"; case .window: "Window"; case .display(_, let n): display(in: displays)?.name ?? "\(n) (not connected)"; case .ndi(let n): "NDI \(n)"; case .syphon(let n): "Syphon \(n) (not available)" }
    }
}
