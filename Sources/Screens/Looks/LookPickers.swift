import SwiftUI
import Core
import Render

/// Every theme on disk, read again whenever a menu that needs them appears.
struct ThemePicker: View {
    let context: AppContext
    @Binding var theme: ThemeReference?
    @State private var themes: [(name: String, slides: [(id: String, name: String)])] = []
    var body: some View {
        Choice("Text style", current: title) {
            Tick("As in the song", theme == nil) { theme = nil }
            if !themes.isEmpty { Divider() }
            ForEach(themes, id: \.name) { t in Menu(t.name) { ForEach(t.slides, id: \.id) { s in Tick(s.name, theme == ThemeReference(theme: t.name, slideID: s.id)) { theme = ThemeReference(theme: t.name, slideID: s.id) } } } }
            if themes.isEmpty { Button("No themes yet. Make one in the theme editor.") {}.disabled(true) }
        }.help(title).onAppear(perform: load).onHover { if $0 { load() } }
    }
    private var title: String {
        guard let t = theme else { return "As in the song" }
        guard let m = themes.first(where: { $0.name == t.theme }) else { return themes.isEmpty ? t.theme : "\(t.theme) (missing)" }
        return "\(m.name) · \(m.slides.first { $0.id == t.slideID }?.name ?? "missing slide")"
    }
    private func load() { themes = context.workspace.themeNames().compactMap { n in context.workspace.theme(n).map { t in (n, t.slides.enumerated().map { ($1.id, $1.name.isEmpty ? "Slide \($0 + 1)" : $1.name) }) } } }
}
struct MaskPicker: View {
    @ObservedObject var store: Store<MaskSpec>
    @Binding var mask: UUID?
    let edit: (UUID?) -> Void
    var body: some View {
        Choice("Mask", current: mask.map { m in store.items.first { $0.id == m }?.name ?? "Missing" } ?? "None") {
            Tick("None", mask == nil) { mask = nil }; Divider(); ForEach(store.items) { m in Tick(m.name, m.id == mask) { mask = m.id } }
            Divider(); Button("Edit masks…") { edit(mask) }
        }
    }
}

/// The Look on air, one click away in the toolbar.
struct LookPicker: View {
    let model: ScreensModel
    @ObservedObject private var looks: LookController
    init(model m: ScreensModel) { model = m; looks = m.looks }
    var body: some View {
        Menu {
            ForEach(looks.presets) { l in Tick(l.name, l.id == looks.current.id) { looks.use(l.id) } }
            if looks.isEdited { Divider(); Button("Save changes to “\(looks.current.name)”") { looks.saveLive() }; Button("Undo changes") { looks.revert() } }
            Divider(); Button("Edit Looks…") { model.open(.looks) }
        } label: {
            HStack(spacing: DS.Space.s) { Image(systemName: "square.3.layers.3d").font(DS.small); Text(looks.current.name + (looks.isEdited ? " •" : "")).lineLimit(1).frame(maxWidth: 160, alignment: .leading).fixedSize(); Image(systemName: "chevron.down").font(DS.caption).foregroundStyle(DS.ink3) }
                .font(DS.strong).padding(.horizontal, DS.Space.l).frame(height: DS.Height.control).overlay { Capsule(style: .circular).strokeBorder(DS.line2) }.contentShape(.capsule)
        }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize().help(looks.isEdited ? "Look, with changes that are not saved" : "Look").accessibilityLabel("Look").accessibilityValue(looks.current.name)
    }
}
