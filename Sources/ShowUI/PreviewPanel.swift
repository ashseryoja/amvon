import Core
import ProFormat
import Render
import SwiftUI

/// What the audience sees, and the buttons that take it away.
struct PreviewPanel: View {
    let context: AppContext
    @ObservedObject var model: ShowModel
    @ObservedObject var screens: Store<ScreenSpec>
    init(model: ShowModel) { self.model = model; context = model.context; screens = model.context.workspace.screens }
    var body: some View {
        let list = screens.items.filter { !$0.isStage }, current = list.first { $0.id == model.previewScreen }
        VStack(spacing: DS.Space.m) {
            if let current {
                OutputPreview(context, screenID: current.id).aspectRatio(current.size.width / max(current.size.height, 1), contentMode: .fit)
                    .clipShape(.rect(cornerRadius: DS.Radius.m, style: .continuous)).overlay { RoundedRectangle(cornerRadius: DS.Radius.m, style: .continuous).strokeBorder(DS.line) }
                    .frame(maxHeight: 260).fixedSize(horizontal: false, vertical: true).frame(maxWidth: .infinity).accessibilityLabel("Preview of \(current.name)")
                HStack(spacing: DS.Space.m) {
                    if list.count > 1 { DropMenu(current.name, symbol: "display") { ForEach(list) { s in Button(s.name) { model.options.previewScreen = s.id } } } } else { Text(current.name).font(DS.small).foregroundStyle(DS.ink3) }
                    Spacer(minLength: 0)
                    AirState(live: context.live)
                }
            } else { EmptyState("display", "No screen", hint: "Add an audience screen in the screen setup.").frame(height: 140) }
            ClearBar(context: context, live: context.live)
        }.padding(DS.Space.l)
    }
}
private struct AirState: View {
    @ObservedObject var live: LiveState
    var body: some View { HStack(spacing: DS.Space.s) { Circle().fill(live.audienceEnabled ? DS.live : DS.ink4).frame(width: 7, height: 7); Text(live.audienceEnabled ? "Live" : "Output off").font(DS.small).foregroundStyle(live.audienceEnabled ? DS.ink : DS.ink3) }.accessibilityElement(children: .combine) }
}
/// One button per layer: bright when something is on it, faint when it is empty.
struct ClearBar: View {
    let context: AppContext
    @ObservedObject var live: LiveState
    var body: some View {
        let any = ClearTarget.all.contains { live.isActive($0.layer) }
        HStack(spacing: DS.Space.xs) {
            ForEach(ClearTarget.all, id: \.layer) { t in
                let on = live.isActive(t.layer)
                Button { context.commands.run(.clear(t.layer)) } label: {
                    VStack(spacing: 3) { Image(systemName: t.symbol).font(DS.body).frame(height: 16); Text(t.key.map { "F\($0)" } ?? " ").font(DS.text(9, .medium)).foregroundStyle(on ? DS.ink2 : DS.ink4) }
                        .foregroundStyle(on ? DS.ink : DS.ink4).frame(maxWidth: .infinity, minHeight: 40).background(on ? DS.pressed : .clear, in: .rect(cornerRadius: DS.Radius.s, style: .continuous)).contentShape(.rect)
                }.buttonStyle(.plain).help("Clear \(t.title.lowercased())" + (t.key.map { " (F\($0))" } ?? "")).accessibilityLabel("Clear \(t.title.lowercased())").accessibilityValue(on ? "Showing" : "Empty")
            }
            Button { context.commands.run(.clearAll) } label: {
                VStack(spacing: 3) { Image(systemName: "xmark").font(DS.strong).frame(height: 16); Text("F1").font(DS.text(9, .medium)) }
                    .foregroundStyle(any ? .black : DS.ink4).frame(maxWidth: .infinity, minHeight: 40).background(any ? .white : DS.raised, in: .rect(cornerRadius: DS.Radius.s, style: .continuous)).contentShape(.rect)
            }.buttonStyle(.plain).help("Clear everything (F1)").accessibilityLabel("Clear everything")
        }
    }
}
