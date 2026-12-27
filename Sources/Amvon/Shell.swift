import SwiftUI
import Core
import Render

enum Palette {
    static let window = Color(red: 0.075, green: 0.086, blue: 0.11), panel = Color(red: 0.105, green: 0.12, blue: 0.15), line = Color.white.opacity(0.07)
    static let accent = Color(red: 0.13, green: 0.72, blue: 0.65), live = Color(red: 0.95, green: 0.33, blue: 0.31)
}

/// Lays out whatever the modules registered. It knows nothing about any single feature.
struct Shell: View {
    let context: AppContext
    @ObservedObject var ui: UIRegistry
    @ObservedObject var live: LiveState
    init(_ c: AppContext) { context = c; ui = c.ui; live = c.live }
    var body: some View {
        VStack(spacing: 0) {
            HStack(spacing: 10) {
                Picker("", selection: $ui.mode) { ForEach(ui.entries(.mode)) { Label($0.title, systemImage: $0.symbol).tag($0.id) } }.pickerStyle(.segmented).labelsHidden().fixedSize()
                ForEach(ui.entries(.toolbar)) { $0.view() }
                Spacer()
                ForEach(ui.entries(.window)) { w in Button { ui.openWindow(w.id) } label: { Label(w.title, systemImage: w.symbol) }.help(w.title) }.labelStyle(.iconOnly)
                Air(title: "Audience", on: $live.audienceEnabled); Air(title: "Stage", on: $live.stageEnabled)
            }.padding(.horizontal, 12).padding(.vertical, 8).background(Palette.panel)
            Palette.line.frame(height: 1)
            HSplitView {
                if ui.mode == "show", !ui.entries(.sidebar).isEmpty { VSplitView { ForEach(ui.entries(.sidebar)) { $0.view().frame(minHeight: 120) } }.frame(minWidth: 200, idealWidth: 250, maxWidth: 380).background(Palette.panel) }
                VSplitView {
                    Group { if let m = ui.entries(.mode).first(where: { $0.id == ui.mode }) { m.view().id(m.id) } else { ContentUnavailableView("No modules loaded", systemImage: "square.dashed") } }
                        .frame(minWidth: 480, maxWidth: .infinity, minHeight: 260, maxHeight: .infinity)
                    if ui.mode == "show" { ForEach(ui.entries(.bottom)) { $0.view().frame(minHeight: 120, idealHeight: 220) } }
                }
                if ui.mode == "show" {
                    VStack(spacing: 0) {
                        ForEach(ui.entries(.preview)) { $0.view() }
                        ForEach(ui.entries(.transport)) { $0.view() }
                        let tools = ui.entries(.tool)
                        HStack(spacing: 2) { ForEach(tools) { t in
                            Button { ui.tool = t.id } label: { Image(systemName: t.symbol).frame(maxWidth: .infinity, minHeight: 26).background((ui.tool ?? tools.first?.id) == t.id ? Palette.accent.opacity(0.25) : .clear, in: .rect(cornerRadius: 6)).contentShape(.rect) }.buttonStyle(.plain).help(t.title).accessibilityLabel(t.title)
                        } }.padding(6)
                        if let t = tools.first(where: { $0.id == ui.tool }) ?? tools.first { t.view().frame(maxHeight: .infinity) } else { Spacer() }
                    }.frame(minWidth: 280, idealWidth: 330, maxWidth: 460).background(Palette.panel)
                }
            }
        }.background(Palette.window).tint(Palette.accent).preferredColorScheme(.dark)
    }
}
struct Air: View {
    let title: String; @Binding var on: Bool
    var body: some View { Toggle(isOn: $on) { Label(title, systemImage: on ? "dot.radiowaves.left.and.right" : "circle.slash") }.toggleStyle(.button).tint(Palette.live).help(on ? "Turn \(title) output off" : "Turn \(title) output on") }
}
struct SettingsRoot: View {
    let context: AppContext; @State private var selected: String?
    var body: some View {
        let all = context.ui.entries(.settings)
        NavigationSplitView { List(all, selection: $selected) { Label($0.title, systemImage: $0.symbol).tag($0.id) } } detail: { if let e = all.first(where: { $0.id == selected }) ?? all.first { ScrollView { e.view().padding(20).frame(maxWidth: .infinity, alignment: .leading) } } }
            .frame(minWidth: 720, minHeight: 480).preferredColorScheme(.dark)
    }
}
