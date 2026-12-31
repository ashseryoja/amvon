import Core
import ProFormat
import Render
import SwiftUI

/// What the audience sees, and the buttons that take it away.
struct PreviewPanel: View {
    let context: AppContext
    @ObservedObject var model: ShowModel
    @ObservedObject var screens: Store<ScreenSpec>
    let showsSlide: Bool
    init(model: ShowModel, showsSlide: Bool = false) { self.model = model; self.showsSlide = showsSlide; context = model.context; screens = model.context.workspace.screens }
    var body: some View {
        let list = screens.items.filter { !$0.isStage }, current = list.first { $0.id == model.previewScreen }
        VStack(spacing: DS.Space.m) {
            if let current {
                OutputPreview(context, screenID: current.id).aspectRatio(current.size.width / max(current.size.height, 1), contentMode: .fit)
                    .clipShape(.rect(cornerRadius: DS.Radius.m, style: .continuous)).overlay { RoundedRectangle(cornerRadius: DS.Radius.m, style: .continuous).strokeBorder(DS.line) }
                    .frame(maxHeight: 260).fixedSize(horizontal: false, vertical: true).frame(maxWidth: .infinity).accessibilityLabel("Preview of \(current.name)")
                HStack(spacing: DS.Space.m) {
                    if list.count > 1 { Choice("Screen in the preview", current: current.name, symbol: "display", look: .pill) { ForEach(list) { s in Button(s.name) { model.options.previewScreen = s.id } } } } else { Text(current.name).font(DS.small).foregroundStyle(DS.ink3) }
                    Spacer(minLength: 0)
                    AirState(live: context.live)
                }
            } else { EmptyState("display", "No screen", hint: "Add an audience screen in the screen setup.").frame(height: 140) }
            if showsSlide { SlideSteps(context: context) }
            ClearBar(context: context, live: context.live)
        }.padding(DS.Space.l)
    }
}
/// The slide on the screen, and the ones beside it a click away. For places without the slides themselves.
private struct SlideSteps: View {
    struct Line: Equatable { var name: String, detail: String }
    let context: AppContext
    @StateObject private var line: Part<Line?>
    init(context: AppContext) {
        self.context = context
        _line = StateObject(wrappedValue: Part(context.live) { l in l.slide.map { s in
            let name = s.document?.deletingPathExtension().lastPathComponent, place = s.total > 1 ? "\(s.index + 1) of \(s.total)" : ""
            return Line(name: name ?? (s.groupName.isEmpty ? "Slide" : s.groupName), detail: [name == nil ? "" : s.groupName, place].filter { !$0.isEmpty }.joined(separator: ", "))
        } })
    }
    var body: some View {
        HStack(spacing: DS.Space.s) {
            IconButton("chevron.left", "Previous slide", size: 28) { context.commands.run(.previousSlide) }.disabled(line.value == nil)
            VStack(spacing: 1) {
                Text(line.value?.name ?? "No slide on the screen").font(line.value == nil ? DS.small : DS.strong).foregroundStyle(line.value == nil ? DS.ink3 : DS.ink)
                if let d = line.value?.detail, !d.isEmpty { Text(d).font(DS.caption).foregroundStyle(DS.ink3) }
            }.lineLimit(1).truncationMode(.middle).frame(maxWidth: .infinity, minHeight: 34).accessibilityElement(children: .combine)
            IconButton("chevron.right", "Next slide", size: 28) { context.commands.run(.nextSlide) }.disabled(line.value == nil)
        }
    }
}
private struct AirState: View {
    @StateObject private var on: Part<Bool>
    init(live: LiveState) { _on = StateObject(wrappedValue: Part(live) { $0.audienceEnabled }) }
    var body: some View { HStack(spacing: DS.Space.s) { Circle().fill(on.value ? DS.live : DS.ink4).frame(width: 7, height: 7); Text(on.value ? "Live" : "Output off").font(DS.small).foregroundStyle(on.value ? DS.ink : DS.ink3) }.accessibilityElement(children: .combine) }
}
/// One button per layer: bright when something is on it, faint when it is empty.
struct ClearBar: View {
    let context: AppContext
    @StateObject private var active: Part<Set<OutputLayer>>
    init(context: AppContext, live: LiveState) { self.context = context; _active = StateObject(wrappedValue: Part(live) { l in Set(ClearTarget.all.map(\.layer).filter(l.isActive)) }) }
    var body: some View {
        let any = !active.value.isEmpty
        HStack(spacing: DS.Space.xs) {
            ForEach(ClearTarget.all, id: \.layer) { t in
                let on = active.value.contains(t.layer)
                Button { context.commands.run(.clear(t.layer)) } label: {
                    VStack(spacing: 3) { Image(systemName: t.symbol).font(DS.body).frame(height: 16); Text(t.key.map { "F\($0)" } ?? " ").font(DS.text(9, .medium)).foregroundStyle(on ? DS.ink2 : DS.ink4) }
                        .foregroundStyle(on ? DS.ink : DS.ink4).frame(maxWidth: .infinity, minHeight: 40).background(on ? DS.pressed : .clear, in: .rect(cornerRadius: DS.Radius.s, style: .continuous)).contentShape(.rect)
                }.buttonStyle(.plain).help("Clear \(t.title.lowercased())" + (t.key.map { " (F\($0))" } ?? "")).accessibilityLabel("Clear \(t.title.lowercased())").accessibilityValue(on ? "Showing" : "Empty")
            }
            Button { context.commands.run(.clearAll) } label: {
                VStack(spacing: 3) { Image(systemName: "xmark").font(DS.strong).frame(height: 16); Text("F1").font(DS.text(9, .medium)) }
                    .foregroundStyle(any ? DS.bg : DS.ink4).frame(maxWidth: .infinity, minHeight: 40).background(any ? DS.ink : DS.raised, in: .rect(cornerRadius: DS.Radius.s, style: .continuous)).contentShape(.rect)
            }.buttonStyle(.plain).help("Clear everything (F1)").accessibilityLabel("Clear everything")
        }
    }
}
