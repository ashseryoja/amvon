import AppKit
import SwiftUI
import Core
import ProFormat
import Render

/// All screens on the left, the chosen one on the right: its outputs as boxes, and below them the settings of the chosen output.
struct ScreenSetupView: View {
    @ObservedObject var model: ScreensModel
    @ObservedObject private var store: Store<ScreenSpec>
    @ObservedObject private var outputs: OutputController
    @ObservedObject private var live: LiveState
    @State private var keys = ListKeys()
    init(model m: ScreensModel) { model = m; store = m.context.workspace.screens; outputs = m.outputs; live = m.context.live }
    private var selected: ScreenSpec? { model.screens[model.screen] ?? store.items.first }

    var body: some View {
        HStack(spacing: 0) {
            VStack(spacing: 0) {
                ScrollView {
                    VStack(alignment: .leading, spacing: DS.Space.l) {
                        group("Audience", isStage: false, $live.audienceEnabled); group("Stage", isStage: true, $live.stageEnabled)
                    }.padding(DS.Space.m)
                }.listKeys(keys, in: store.items.filter { !$0.isStage }.map(\.id) + store.items.filter(\.isStage).map(\.id), chosen: selected?.id, choose: { model.screen = $0 }, delete: { id in model.screens[id].map(model.delete) })
                Hairline()
                VStack(spacing: DS.Space.xs) {
                    Toggle("Identify displays", isOn: Binding(get: { outputs.isIdentifying }, set: { outputs.keepIdentifying($0) })).toggleStyle(.ds).frame(minHeight: DS.Height.control).help("Shows a number on every display")
                    if let s = selected { TestPictures(outputs: outputs, screen: s) }
                }.padding(.horizontal, DS.Space.xl).padding(.vertical, DS.Space.m)
            }.frame(width: 240)
            Hairline(vertical: true)
            if let s = selected { ScreenDetail(model: model, outputs: outputs, live: live, screen: model.screens.binding(s)).id(s.id) }
            else { EmptyState("display", "No screens yet", hint: "Add one with the plus beside Audience or Stage: a display, a window or an NDI signal.") }
        }
        .onAppear { outputs.apply() }.onDisappear { outputs.keepIdentifying(false) }
    }
    private func group(_ title: String, isStage: Bool, _ on: Binding<Bool>) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            HStack(spacing: DS.Space.m) {
                Switch(on.wrappedValue ? "Turn \(title.lowercased()) off" : "Turn \(title.lowercased()) on", on)
                Text(title).font(DS.title).accessibilityAddTraits(.isHeader); if on.wrappedValue { Circle().fill(DS.live).frame(width: 7, height: 7).help("On air") }
                Spacer(minLength: 0); IconMenu("plus", isStage ? "Add a stage screen" : "Add an audience screen") { NewScreenMenu(model: model, displays: outputs.displays, isStage: isStage) }
            }.padding(.horizontal, DS.Space.m).frame(height: 40)
            SideRows(list: model.screens, among: { $0.isStage == isStage }, kind: title, duplicate: { model.duplicateScreen($0) }, delete: model.delete, extra: { _ in }) { s in
                ScreenRow(screen: s, outputs: outputs, signals: outputs.signals, selected: s.id == selected?.id) { model.screen = s.id; keys.take() }
            }
            if !store.items.contains(where: { $0.isStage == isStage }) { Text(isStage ? "Helps the people on stage" : "Shows slides and media").font(DS.small).foregroundStyle(DS.ink3).padding(.horizontal, DS.Space.m).frame(minHeight: DS.Height.row) }
        }
    }
}

/// Everything a new screen can be shown on.
private struct NewScreenMenu: View {
    let model: ScreensModel, displays: [DisplayInfo], isStage: Bool
    private static let sizes = [ProSize(1280, 720), ProSize(1920, 1080), ProSize(3840, 2160)]
    var body: some View {
        Section("Displays") { ForEach(displays) { d in Button("\(d.name), \(d.summary)") { model.addScreen(isStage: isStage, to: .display(d)) } } }
        Section("Network") { Menu("NDI signal") {
            ForEach(SignalFormat.all) { f in Button(f.title) { add(f) } }
            Divider(); Button("Own size…") { add(.usual); model.wantsOwnFormat = model.screen }
        } }
        Section("On this Mac") {
            Menu("Window") { ForEach(Self.sizes, id: \.text) { s in Button(s.text) { model.addScreen(isStage: isStage, to: .window, size: s) } } }
            Menu("Placeholder") { ForEach(Self.sizes, id: \.text) { s in Button(s.text) { model.addScreen(isStage: isStage, to: .nowhere, size: s) } } }
        }
        Section("Several outputs") {
            Button("Mirrored") { model.addScreen(isStage: isStage, to: .nowhere, arrangement: .mirror) }
            Button("Grid") { model.addScreen(isStage: isStage, to: .nowhere, arrangement: .grid(rows: 1, columns: 2)) }
            Button("Edge blend") { model.addScreen(isStage: isStage, to: .nowhere, arrangement: .edgeBlend(overlap: 0.15)) }
        }
    }
    private func add(_ f: SignalFormat) { model.addScreen(isStage: isStage, to: .ndi(f, name: model.freeSignalName())) }
}

private struct ScreenRow: View {
    let screen: ScreenSpec
    @ObservedObject var outputs: OutputController
    @ObservedObject var signals: SignalStates
    let selected: Bool, choose: () -> Void
    var body: some View {
        let shown = outputs.plan.items.contains { $0.key.screen == screen.id }, wrong = outputs.check.problems.first { $0.key.screen == screen.id }
        let receivers = signals.all.filter { $0.key.screen == screen.id }.reduce(0) { $0 + $1.value.receivers }
        Button(action: choose) {
            HStack(spacing: DS.Space.m) {
                VStack(alignment: .leading, spacing: 1) { Text(screen.name).lineLimit(1); Text((screen.outputs.first?.isNDI == true ? "NDI, " : "") + screen.size.text).font(DS.caption).foregroundStyle(DS.ink3).monospacedDigit() }
                Spacer(minLength: 0)
                if receivers > 0 { Text("\(receivers)").font(DS.caption).foregroundStyle(DS.ink3).monospacedDigit().help("Received by \(receivers)").accessibilityLabel("Received by \(receivers)") }
                if shown { Circle().fill(DS.live).frame(width: 7, height: 7).help("On air") } else if let wrong { Image(systemName: "exclamationmark.circle").font(DS.small).foregroundStyle(DS.ink3).help(wrong.text) }
            }.padding(.vertical, 5).dsRow(selected: selected)
        }.buttonStyle(.plain).help(screen.name).accessibilityAddTraits(selected ? .isSelected : [])
    }
}
private struct TestPictures: View {
    @ObservedObject var outputs: OutputController
    let screen: ScreenSpec
    var body: some View {
        let on = outputs.patterns[screen.id]
        Choice("Test picture on \(screen.name)", current: on.map { "Test: \($0.title)" } ?? "Test picture") { Tick("Off", on == nil) { outputs.setPattern(nil, on: screen.id) }; Divider(); ForEach(TestPattern.allCases) { p in Tick(p.title, p == on) { outputs.setPattern(p, on: screen.id) } } }
    }
}
