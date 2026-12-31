import SwiftUI
import Core
import ProFormat
import Render

/// Which Look the window is on: the one on air, or a saved one.
enum LookChoice: Hashable { case live, saved(UUID) }

/// The Look on air and the saved ones on the left, on the right what each screen shows with the chosen one.
struct LooksView: View {
    @ObservedObject var model: ScreensModel
    @ObservedObject private var looks: LookController
    @ObservedObject private var live: LiveState
    @ObservedObject private var screens: Store<ScreenSpec>
    @State private var naming = false
    @State private var room = 700.0
    init(model m: ScreensModel) { model = m; looks = m.looks; live = m.context.live; screens = m.context.workspace.screens }

    private var choice: LookChoice { get { model.look } nonmutating set { model.look = newValue } }
    private var shown: LookSpec { if case .saved(let id) = choice { looks.presets.first { $0.id == id } ?? looks.current } else { looks.current } }
    private var isLive: Bool { if case .saved(let id) = choice { !looks.presets.contains { $0.id == id } } else { true } }
    private func edit(_ f: @escaping (inout LookSpec) -> Void) { if case .saved(let id) = choice, !isLive { looks.edit(id, f) } else { looks.editLive(f) } }

    var body: some View {
        let audience = screens.items.filter { !$0.isStage }
        HStack(spacing: 0) {
            SideList("Presets", looks.list, selected: isLive ? nil : shown.id, choose: { choice = .saved($0) }, duplicate: duplicate, delete: model.delete) {
                IconButton("plus", "New Look") { choice = .saved(looks.create()) }
            } top: { liveRow.padding(DS.Space.m); Hairline() } extra: { l in Button("Make live") { looks.use(l.id) }; Divider() } trailing: { l in
                if l.id == looks.current.id { Image(systemName: "checkmark").font(DS.caption).foregroundStyle(DS.ink3).help("Live") }
            }
            Hairline(vertical: true)
            VStack(spacing: 0) {
                header
                Hairline()
                if audience.isEmpty { EmptyState("display", "No audience screens", hint: "A Look says what each audience screen shows.") { Button("Set up screens") { model.section = .screens }.buttonStyle(.ds(.primary)) } }
                else {
                    ScrollView {
                        VStack(alignment: .leading, spacing: DS.Space.l) {
                            ScrollView(.horizontal) { LookMatrix(context: model.context, look: shown, isLive: isLive, screens: audience, edit: { f in model.undo.step { edit(f) } }, editMasks: { model.mask = $0; model.section = .masks }, room: room) }.scrollIndicators(.automatic)
                                .onGeometryChange(for: Double.self) { $0.size.width } action: { room = $0 }
                            StyleChecks(context: model.context, documents: model.context.documents, look: shown, screens: audience)
                        }.padding(.horizontal, DS.Space.xl).padding(.vertical, DS.Space.l)
                    }
                    Hairline()
                    ChangeBar(transition: Binding(get: { shown.transition }, set: { t in edit { $0.transition = t } })).padding(.horizontal, DS.Space.xl).frame(height: 52)
                }
            }
        }
        .onDisappear { model.outputs.keepIdentifying(false) }
    }
    /// What the screens follow at this moment. Changes made here are seen at once and stay out of the preset until they are saved.
    private var liveRow: some View {
        SideRow("Live", selected: isLive) { choice = .live } trailing: {
            Text(looks.current.name + (looks.isEdited ? " •" : "")).font(DS.small).foregroundStyle(DS.ink3).lineLimit(1).help(looks.isEdited ? "With changes that are not saved" : looks.current.name)
            if live.audienceEnabled { Circle().fill(DS.live).frame(width: 7, height: 7).help("On air") }
        }.accessibilityValue(looks.current.name + (looks.isEdited ? ", changed" : ""))
    }
    private func duplicate(_ id: UUID) { if let n = looks.duplicate(id) { choice = .saved(n) } }
    private var header: some View {
        HStack(spacing: DS.Space.m) {
            NameField("Name", shown.name, width: 220) { [id = shown.id] in looks.rename(id, $0) }.id(shown.id)
            if isLive, looks.isEdited { Text("Changed").font(DS.small).foregroundStyle(DS.ink3) }
            Spacer(minLength: 0)
            Identify(outputs: model.outputs)
            if isLive {
                if looks.isEdited, looks.preset != nil { Button("Undo") { looks.revert() }.buttonStyle(.ds()).help("Back to the saved Look") }
                Button("Save") { looks.saveLive() }.buttonStyle(.ds(.primary)).disabled(!looks.isEdited).help("Keep the changes in “\(looks.current.name)”")
                IconMenu("ellipsis", "More") { Button("Save as a new Look…") { naming = true } }
                    .popover(isPresented: $naming, arrowEdge: .bottom) { NamePrompt("Save as a new Look") { looks.saveLive(as: $0) } }
            } else {
                Button("Make live") { looks.use(shown.id); choice = .live }.buttonStyle(.ds(.primary)).help("Show this Look on the screens")
                IconMenu("ellipsis", "More") { ItemMenu(list: looks.list, item: shown, duplicate: duplicate, delete: model.delete) }
            }
        }.padding(.horizontal, DS.Space.xl).frame(height: 56)
    }
}
private struct Identify: View {
    @ObservedObject var outputs: OutputController
    var body: some View { Toggle("Identify displays", isOn: Binding(get: { outputs.isIdentifying }, set: { outputs.keepIdentifying($0) })).toggleStyle(.ds).fixedSize().help("Shows a number on every display") }
}
/// How one Look turns into the next.
private struct ChangeBar: View {
    @Binding var transition: Core.Transition
    var body: some View {
        HStack(spacing: DS.Space.l) {
            Image(systemName: "square.on.square").font(DS.title).foregroundStyle(DS.ink3).accessibilityHidden(true)
            TransitionFields($transition, label: "Change of Look").frame(width: 260)
            if transition.kind != .cut {
                SlimSlider("Seconds", value: Binding(get: { min(transition.duration, 5) }, set: { transition.duration = ($0 * 10).rounded() / 10 }), in: 0...5).frame(width: 180)
            }
            Spacer(minLength: 0)
        }
    }
}
