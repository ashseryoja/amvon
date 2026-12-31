import AppKit
import SwiftUI
import Core
import Render
import ProFormat

/// What is deleted only after a question, because somebody sees it right now. Everything else goes at once and can be taken back.
struct Deletion: Identifiable {
    let id = UUID(), name: String
    /// What people would notice.
    let why: String
    let run: () -> Void
}

/// What the module's windows share.
@MainActor final class ScreensModel: ObservableObject {
    let context: AppContext
    let preferences: Store<ScreensPreferences>
    let looks: LookController
    let outputs: OutputController
    /// Takes back what was changed in the window, never anything of the open song.
    let undo = UndoHub()
    let screens: EditedList<ScreenSpec>, layouts: EditedList<StageLayoutSpec>, masks: EditedList<MaskSpec>
    /// Where the window is, so menus and buttons can point it somewhere.
    @Published var section = ScreensSection.screens
    @Published var screen: UUID?
    @Published var look = LookChoice.live
    @Published var layout: UUID?
    @Published var mask: UUID?
    /// Which settings of an output are open, the same for every screen.
    @Published var tab = OutputTab.hardware
    /// The screen whose signal or part of a display is set by numbers although it has one of the usual ones.
    @Published var wantsOwnFormat: UUID?
    @Published var wantsOwnPart: UUID?
    @Published var asking: Deletion?
    func open(_ s: ScreensSection) { section = s; context.ui.openWindow("screens") }
    var settings: ScreensPreferences {
        get { preferences.items.first ?? ScreensPreferences() }
        set { objectWillChange.send(); preferences.items = [newValue] }
    }
    init(_ c: AppContext, outputs o: OutputController? = nil) {
        context = c
        preferences = c.workspace.list("screens-preferences", defaults: [ScreensPreferences()])
        screens = EditedList(c.workspace.screens, "screen", undo); layouts = EditedList(c.workspace.stageLayouts, "layout", undo); masks = EditedList(c.workspace.masks, "mask", undo)
        looks = LookController(c, preferences: preferences, undo: undo)
        outputs = o ?? OutputController(c, presenter: CommandLine.arguments.contains("--snapshot") ? NoOutput() : nil)
        // Offered once; deleting them all is respected.
        if !settings.hasStartingLayouts {
            settings.hasStartingLayouts = true
            if c.workspace.stageLayouts.items.isEmpty { c.workspace.stageLayouts.items = StageLayoutSpec.startingLayouts }
        }
        outputs.needsSetup = { [weak self] in self?.open(.screens) }
        outputs.controlsSlides = { [weak self] in self?.settings.controlsSlidesFromOutputs ?? false }
        if let s = option("--section").flatMap(ScreensSection.init) { section = s }; if let t = option("--output").flatMap(OutputTab.init) { tab = t }
    }
    /// For looking at one page without a click.
    private func option(_ name: String) -> String? { let a = CommandLine.arguments; return a.firstIndex(of: name).flatMap { a.indices.contains($0 + 1) ? a[$0 + 1] : nil } }

    // MARK: Screens
    @discardableResult func addScreen(isStage: Bool, to d: Destination, arrangement: ScreenSpec.Arrangement = .single, size: ProSize? = nil) -> UUID {
        var s = ScreenSpec(name: isStage ? "Stage" : "Audience", isStage: isStage)
        if case .ndi = d { s.name = "NDI signal" }
        if arrangement != .single { if arrangement == .mirror { s.outputs.append(OutputTarget()) }; s.rearrange(arrangement) }
        if let size { s.fill(size) }
        s.send(0, to: d); let id = screens.add(s); screen = id
        return id
    }
    /// Signals are told apart by their names alone, so each gets one of its own.
    func freeSignalName(_ base: String = "Amvon") -> String { base.free(among: screens.items.flatMap(\.outputs).compactMap { if case .ndi(let n) = $0.kind { n } else { nil } }) }
    /// The copy looks the same but has no output yet: two screens cannot fill one display.
    @discardableResult func duplicateScreen(_ id: UUID) -> UUID? {
        let copy = screens.duplicate(id) { s in for n in s.outputs.indices { s.outputs[n].kind = .none; s.outputs[n].displayUUID = nil } }
        if let copy { looks.changeAll("Duplicate screen") { $0.screens[copy] = $0.screens[id] }; screen = copy }
        return copy
    }
    func deleteScreen(_ id: UUID) {
        guard let s = screens[id] else { return }
        if screen == id { screen = screens.items.filter { $0.isStage == s.isStage }.map(\.id).neighbour(of: id) }
        outputs.setPattern(nil, on: id)
        looks.changeAll("Delete screen") { $0.screens[id] = nil }; screens.delete(id)
        deleted(s.name)
    }

    // MARK: Deleting
    func delete(_ s: ScreenSpec) { ask(s.name, outputs.plan.items.contains { $0.key.screen == s.id } ? "It is on air. Its output goes dark." : nil) { self.deleteScreen(s.id) } }
    func delete(_ l: LookSpec) {
        guard looks.list.canDelete else { return }
        if look == .saved(l.id) { look = looks.presets.map(\.id).neighbour(of: l.id).map(LookChoice.saved) ?? .live }
        looks.delete(l.id); deleted(l.name)
    }
    func delete(_ l: StageLayoutSpec) {
        let isSeen = outputs.plan.items.contains { $0.isStage && StageCompositor.layout(for: $0.key.screen, in: context.workspace).id == l.id }
        ask(l.name, isSeen ? "The people on stage see it now. They get the first layout instead." : nil) { [self] in delete(l, layouts, \.layout) }
    }
    func delete(_ m: MaskSpec) {
        let isSeen = outputs.plan.items.contains { !$0.isStage && looks.current.screen($0.key.screen).mask == m.id }
        ask(m.name, isSeen ? "It is on air. The screens that use it are no longer covered." : nil) { [self] in delete(m, masks, \.mask) }
    }
    private func delete<Item: NamedItem>(_ i: Item, _ list: EditedList<Item>, _ chosen: ReferenceWritableKeyPath<ScreensModel, UUID?>) {
        if self[keyPath: chosen] == i.id { self[keyPath: chosen] = list.items.map(\.id).neighbour(of: i.id) }
        list.delete(i.id); deleted(i.name)
    }
    private func ask(_ name: String, _ why: String?, _ run: @escaping () -> Void) { if let why { asking = Deletion(name: name, why: why, run: run) } else { run() } }
    func deleted(_ name: String) { context.postUndoable("Deleted “\(name)”.", by: undo) }
}
/// Stands in for windows while the app only draws a picture of itself.
@MainActor private final class NoOutput: OutputPresenter {
    private final class Nothing: OutputPresenting { func update(_ item: OutputPlan.Item) {}; func show(_ pattern: TestPattern?) {}; func close() {} }
    func present(_ item: OutputPlan.Item, context: AppContext, closed: @escaping () -> Void, key: @escaping (NSEvent) -> Bool) -> any OutputPresenting { Nothing() }
}
