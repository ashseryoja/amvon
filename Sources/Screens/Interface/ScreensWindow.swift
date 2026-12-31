import SwiftUI
import Core
import ProFormat
import Render

enum ScreensSection: String, CaseIterable { case screens, looks, stage, masks
    var title: String { switch self { case .screens: "Screens"; case .looks: "Looks"; case .stage: "Stage layouts"; case .masks: "Masks" } }
    var symbol: String { switch self { case .screens: "display.2"; case .looks: "square.3.layers.3d"; case .stage: "music.mic"; case .masks: "circle.dashed" } }
}
/// One window for everything about screens, so the toolbar needs one button.
struct ScreensWindow: View {
    @ObservedObject var model: ScreensModel
    var body: some View {
        VStack(spacing: 0) {
            Segments($model.section, ScreensSection.allCases.map { .init($0, $0.title, symbol: $0.symbol) }).padding(.vertical, DS.Space.m)
            Hairline()
            switch model.section {
            case .screens: ScreenSetupView(model: model)
            case .looks: LooksView(model: model)
            case .stage: StageLayoutsView(model: model)
            case .masks: MasksView(model: model)
            }
        }.background { QuietStart() }.background(WindowUndo { [undo = model.undo] in undo.lists })
            .alert("Delete “\(model.asking?.name ?? "")”?", isPresented: Binding(get: { model.asking != nil }, set: { if !$0 { model.asking = nil } }), presenting: model.asking) { d in
                Button("Cancel", role: .cancel) {}; Button("Delete", role: .destructive, action: d.run)
            } message: { Text($0.why) }
    }
}

struct ScreensSettingsView: View {
    @ObservedObject var model: ScreensModel
    @State private var statistics = RenderStatistics.shared.summary
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.m) {
            Toggle("Turn Audience on when Amvon opens", isOn: $model.settings.turnsOnAudience)
            Toggle("Turn Stage on when Amvon opens", isOn: $model.settings.turnsOnStage)
            Toggle("Space and arrow keys change slides from an output window", isOn: $model.settings.controlsSlidesFromOutputs)
            SectionLabel("Drawing speed").padding(.top, DS.Space.l)
            Field("Drawing a slide, slowest") { Text(statistics.count == 0 ? "Nothing drawn yet" : "\(statistics.slowestDraw.formatted(.number.precision(.fractionLength(1)))) ms, in the background").foregroundStyle(DS.ink3).monospacedDigit() }
            Field("Interface held up, slowest") { Text(statistics.count == 0 ? "Nothing drawn yet" : "\(statistics.slowestMain.formatted(.number.precision(.fractionLength(1)))) ms of a 16.7 ms frame").foregroundStyle(statistics.slowestMain > 16.7 ? DS.warn : DS.ink3).monospacedDigit() }
            Button("Screens, Looks and layouts…") { model.open(.screens) }.buttonStyle(.ds(.outline)).padding(.top, DS.Space.l)
        }.toggleStyle(.ds).task { while !Task.isCancelled { statistics = RenderStatistics.shared.summary; try? await Task.sleep(for: .seconds(1)) } }
    }
}
