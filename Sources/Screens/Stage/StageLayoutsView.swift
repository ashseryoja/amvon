import SwiftUI
import Core
import Render

/// The layouts on the left, the chosen one on the right.
struct StageLayoutsView: View {
    @ObservedObject var model: ScreensModel
    @ObservedObject private var store: Store<StageLayoutSpec>
    @ObservedObject private var screens: Store<ScreenSpec>
    @ObservedObject private var live: LiveState
    init(model m: ScreensModel) { model = m; store = m.context.workspace.stageLayouts; screens = m.context.workspace.screens; live = m.context.live }
    private var selected: StageLayoutSpec? { model.layouts[model.layout] ?? store.items.first }

    var body: some View {
        HStack(spacing: 0) {
            SideList("Layouts", model.layouts, selected: selected?.id, choose: { model.layout = $0 }, duplicate: { model.layout = model.layouts.duplicate($0) }, delete: model.delete) {
                IconMenu("plus", "Add a layout") {
                    Button("Empty") { add(StageLayoutSpec(name: "Layout")) }; Divider()
                    Section("Start from") { ForEach(StageLayoutSpec.startingLayouts) { l in Button(l.name) { add(l) } } }
                }
            } trailing: { l in
                let users = screens.items.filter { $0.isStage && StageCompositor.layout(for: $0.id, in: model.context.workspace).id == l.id }
                if !users.isEmpty { Image(systemName: "display").font(DS.caption).foregroundStyle(DS.ink3).help("Shown on \(users.map(\.name).formatted())") }
            }
            Hairline(vertical: true)
            if let l = selected { StageLayoutEditor(model: model, screens: screens, live: live, layout: model.layouts.binding(l)).id(l.id) }
            else { EmptyState("music.mic", "No layouts yet", hint: "A layout says what the people on stage see: words, notes, timers and the clock.") { Button("Add three to start with") { StageLayoutSpec.startingLayouts.forEach { model.layouts.add($0) } }.buttonStyle(.ds(.primary)) } }
        }
    }
    /// Boxes get names of their own: two layouts made from the same start must not share them.
    private func add(_ l: StageLayoutSpec) {
        var l = l; l.id = UUID(); for i in l.boxes.indices { l.boxes[i].id = UUID() }
        if let s = screens.items.first(where: \.isStage), l.boxes.isEmpty { l.size = s.size }
        model.layout = model.layouts.add(l)
    }
}
