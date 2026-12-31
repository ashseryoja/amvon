import SwiftUI
import Core
import ProFormat
import Render

/// The masks on the left, the chosen one on the right.
struct MasksView: View {
    @ObservedObject var model: ScreensModel
    @ObservedObject private var store: Store<MaskSpec>
    @ObservedObject private var looks: LookController
    init(model m: ScreensModel) { model = m; store = m.context.workspace.masks; looks = m.looks }
    private var selected: MaskSpec? { model.masks[model.mask] ?? store.items.first }
    private var canvas: ProSize { model.context.workspace.screens.items.first { !$0.isStage }?.size ?? ProSize(1920, 1080) }

    var body: some View {
        let used = Set((looks.presets + [looks.current]).flatMap { $0.screens.values.compactMap(\.mask) })
        HStack(spacing: 0) {
            SideList("Masks", model.masks, selected: selected?.id, choose: { model.mask = $0 }, duplicate: { model.mask = model.masks.duplicate($0) }, delete: model.delete) {
                IconMenu("plus", "Add a mask") { Button("Empty") { add("Mask", []) }; Divider(); ForEach(MaskArt.starters(canvas), id: \.0) { s in Button(s.0) { add(s.0, s.1()) } } }
            } trailing: { m in if used.contains(m.id) { Image(systemName: "square.3.layers.3d").font(DS.caption).foregroundStyle(DS.ink3).help("Used in a Look") } }
            Hairline(vertical: true)
            if let m = selected { MaskEditor(model: model, looks: looks, mask: m).id(m.id) }
            else { EmptyState("circle.dashed", "No masks yet", hint: "A mask covers parts of a screen, for a round wall, a frame or half a projector.") { Button("Round opening") { add("Round opening", MaskArt.starters(canvas)[0].1()) }.buttonStyle(.ds(.primary)); Button("Empty mask") { add("Mask", []) }.buttonStyle(.ds(.outline)) } }
        }
    }
    private func add(_ name: String, _ e: [ProElement]) { var s = MaskArt.empty(canvas); s.elements = e; model.mask = model.masks.add(MaskSpec(name: name, slide: s.raw.encoded())) }
}
