import AppKit
import Combine
import SwiftUI
import Core
import Render
import ProFormat

@MainActor public final class ScreensModule: FeatureModule {
    public static let title = "Screens"
    private(set) var model: ScreensModel?
    private var bag: Set<AnyCancellable> = []
    public init() {}

    public func activate(_ context: AppContext) {
        let m = ScreensModel(context)
        model = m
        // A click first finishes the slide that is on air, then moves on.
        context.commands.register { [weak context] in
            guard $0 == .nextSlide, let context else { return false }
            return Builds.advance(context.live)
        }
        let ui = context.ui
        ui.add(.window, id: "screens", title: "Screens", symbol: "display.2", order: 10) { ScreensWindow(model: m) }
        ui.add(.toolbar, id: "look", title: "Look", symbol: "square.3.layers.3d", order: 50) { LookPicker(model: m) }
        ui.add(.settings, id: "screens", title: "Screens", symbol: "display.2", order: 30) { ScreensSettingsView(model: m) }

        let live = context.live
        ui.addMenu("Screens", "Turn audience on or off", key: "1", modifiers: [.command, .option]) { live.audienceEnabled.toggle() }
        ui.addMenu("Screens", "Turn stage on or off", key: "2", modifiers: [.command, .option]) { live.stageEnabled.toggle() }
        ui.addMenu("Screens", "Turn all outputs off", key: "0", modifiers: [.command, .option]) { m.outputs.turnEverythingOff() }
        ui.addMenu("Screens", "Identify displays", key: "") { m.outputs.identify() }
        ui.addMenu("Screens", "Configure screens…", key: "s", modifiers: [.command, .option]) { m.open(.screens) }
        ui.addMenu("Screens", "Edit Looks…", key: "l", modifiers: [.command, .option]) { m.open(.looks) }
        ui.addMenu("Screens", "Edit stage layouts…", key: "") { m.open(.stage) }
        ui.addMenu("Screens", "Edit masks…", key: "") { m.open(.masks) }
        // Looks by number, rebuilt when the list changes. Command and Control with a number belongs to the views.
        context.workspace.looks.$items.receive(on: DispatchQueue.main).sink { looks in
            ui.setMenu("Screens", owner: "looks", looks.prefix(9).enumerated().map { i, l in ("Use Look “\(l.name)”", "\(i + 1)", [.command, .option, .control], { m.looks.use(l.id) }) })
        }.store(in: &bag)

        // Pictures for documentation and tests must never reach a real display.
        guard !CommandLine.arguments.contains("--snapshot") else { return }
        DispatchQueue.main.async {
            if m.settings.turnsOnAudience { live.audienceEnabled = true }
            if m.settings.turnsOnStage { live.stageEnabled = true }
        }
        NotificationCenter.default.publisher(for: NSApplication.willTerminateNotification).sink { _ in m.preferences.save(); m.outputs.closeSignals() }.store(in: &bag)
    }
}

/// What the module's windows share.
@MainActor final class ScreensModel: ObservableObject {
    let context: AppContext
    let preferences: Store<ScreensPreferences>
    let looks: LookController
    let outputs: OutputController
    /// Where the window is, so menus and buttons can point it somewhere.
    @Published var section = ScreensSection.screens
    @Published var screen: UUID?
    @Published var layout: UUID?
    @Published var mask: UUID?
    /// Which settings of an output are open, the same for every screen.
    @Published var tab = OutputTab.hardware
    /// The screen whose signal or part of a display is set by numbers although it has one of the usual ones.
    @Published var wantsOwnFormat: UUID?
    @Published var wantsOwnPart: UUID?
    func open(_ s: ScreensSection) { section = s; context.ui.openWindow("screens") }
    var settings: ScreensPreferences {
        get { preferences.items.first ?? ScreensPreferences() }
        set { objectWillChange.send(); preferences.items = [newValue] }
    }
    init(_ c: AppContext, outputs o: OutputController? = nil) {
        context = c
        preferences = Store(c.workspace.root.appendingPathComponent("Settings/screens-preferences.json"), defaults: [ScreensPreferences()])
        looks = LookController(c, preferences: preferences)
        outputs = o ?? OutputController(c, presenter: CommandLine.arguments.contains("--snapshot") ? NoOutput() : nil)
        // Offered once; deleting them all is respected.
        if !settings.hasStartingLayouts {
            settings.hasStartingLayouts = true
            if c.workspace.stageLayouts.items.isEmpty { c.workspace.stageLayouts.items = StageLayoutSpec.startingLayouts }
        }
        outputs.needsSetup = { [weak self] in self?.open(.screens) }
        outputs.controlsSlides = { [weak self] in self?.settings.controlsSlidesFromOutputs ?? false }
        if let i = CommandLine.arguments.firstIndex(of: "--section"), CommandLine.arguments.indices.contains(i + 1) { section = ScreensSection(rawValue: CommandLine.arguments[i + 1]) ?? section }
        if let i = CommandLine.arguments.firstIndex(of: "--output"), CommandLine.arguments.indices.contains(i + 1) { tab = OutputTab(rawValue: CommandLine.arguments[i + 1]) ?? tab }
    }

    // MARK: Screens
    private var ws: Workspace { context.workspace }
    func free(_ base: String, _ used: [String]) -> String { var n = 2, name = base; while used.contains(name) { name = "\(base) \(n)"; n += 1 }; return name }
    @discardableResult func addScreen(isStage: Bool) -> UUID {
        let s = ScreenSpec(name: free(isStage ? "Stage" : "Audience", ws.screens.items.map(\.name)), isStage: isStage)
        ws.screens.items.append(s); return s.id
    }
    /// The copy looks the same but has no output yet: two screens cannot fill one display.
    @discardableResult func duplicateScreen(_ id: UUID) -> UUID? {
        guard let i = ws.screens.items.firstIndex(where: { $0.id == id }) else { return nil }
        var s = ws.screens.items[i]; s.id = UUID(); s.name = free(s.name + " copy", ws.screens.items.map(\.name))
        for n in s.outputs.indices { s.outputs[n].kind = .none; s.outputs[n].displayUUID = nil }
        ws.looks.items = ws.looks.items.map { l in var l = l; l.screens[s.id] = l.screens[id]; return l }
        if var e = context.live.editedLook { e.screens[s.id] = e.screens[id]; context.live.editedLook = e }
        ws.screens.items.insert(s, at: i + 1); return s.id
    }
    func deleteScreen(_ id: UUID) {
        outputs.setPattern(nil, on: id)
        ws.screens.items.removeAll { $0.id == id }
        ws.looks.items = ws.looks.items.map { l in var l = l; l.screens[id] = nil; return l }
        context.live.editedLook?.screens[id] = nil
    }
}
/// Stands in for windows while the app only draws a picture of itself.
@MainActor private final class NoOutput: OutputPresenter {
    private final class Nothing: OutputPresenting { func update(_ item: OutputPlan.Item) {}; func show(_ pattern: TestPattern?) {}; func close() {} }
    func present(_ item: OutputPlan.Item, context: AppContext, closed: @escaping () -> Void, key: @escaping (NSEvent) -> Bool) -> any OutputPresenting { Nothing() }
}
