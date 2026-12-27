import SwiftUI
import Combine
import Core
import Render
import ProFormat

/// Everything the views of this module share.
@MainActor final class LiveTools: ObservableObject {
    let context: AppContext, settings: LiveToolsSettings, problems: Problems, engine: LiveEngine, macros: MacroRunner, shortcuts: ShortcutCenter, router = Router()
    private var bag: Set<AnyCancellable> = []
    init(_ context: AppContext, clock: LiveClock = SystemClock(), runsByItself: Bool = true) {
        self.context = context
        settings = LiveToolsSettings(context.workspace); problems = Problems()
        engine = LiveEngine(context, settings: settings, problems: problems, clock: clock, runsByItself: runsByItself)
        macros = MacroRunner(context, problems: problems); shortcuts = ShortcutCenter(context, settings: settings)
        context.commands.register { [weak self] in self?.handle($0) ?? false }
        context.workspace.macros.$items.sink { [weak self] in self?.problems.recheck($0) }.store(in: &bag)
    }
    private func handle(_ c: Command) -> Bool {
        switch c {
        case .timer(let id, let t):
            if !engine.timer(id, t) { problems.report(.missing("timer", id.uuidString)); return false }
        case .message(let id, let tokens): engine.show(message: id, tokens: tokens)
        case .hideMessage(let id): engine.hide(message: id)
        case .prop(let id, let on): engine.show(prop: id, on: on)
        case .stageMessage(let s): engine.showStage(s, flash: settings.config.defaults.stageFlashes)
        case .macro(let id, let name): return macros.run(id: id, name: name)
        case .clearGroup(let id): return clear(id)
        default: return false
        }
        return true
    }
    private func clear(_ id: UUID) -> Bool {
        guard let g = context.workspace.clearGroups.items.first(where: { $0.id == id }) else { problems.report(.missing("clear group", id.uuidString)); return false }
        let live = context.live
        if g.stopsTimelines {
            var paths: [String] = []
            for (layer, slide) in [(OutputLayer.slide, live.slide), (.announcements, live.announcement)] where g.layers.contains(layer) {
                if let p = slide?.document?.path, !paths.contains(p) { paths.append(p) }
            }
            paths.forEach { context.commands.run(.timeline(presentation: $0, play: false)) }
        }
        for l in OutputLayer.allCases where g.layers.contains(l) && live.isActive(l) { live.clear(l) }
        return true
    }
}

@MainActor public final class LiveToolsModule: FeatureModule {
    public static let title = "Live tools"
    private(set) var tools: LiveTools?
    public init() {}
    public func activate(_ context: AppContext) {
        let t = LiveTools(context)
        tools = t
        t.shortcuts.start()
        let ui = context.ui
        t.router.open = { [weak ui] in ui?.openWindow(Router.windowID) }
        ui.add(.tool, id: "timers", title: "Timers", symbol: "timer", order: 30) { TimersPanel(t).modifier(Questions(tools: t, router: t.router)) }
        ui.add(.tool, id: "messages", title: "Messages", symbol: "text.bubble", order: 31) { MessagesPanel(t).modifier(Questions(tools: t, router: t.router)) }
        ui.add(.tool, id: "props", title: "Props", symbol: "seal", order: 32) { PropsPanel(t).modifier(Questions(tools: t, router: t.router)) }
        ui.add(.tool, id: "macros", title: "Macros", symbol: "bolt", order: 33) { MacrosPanel(t).modifier(Questions(tools: t, router: t.router)) }
        ui.add(.tool, id: "clear-groups", title: "Clear groups", symbol: "xmark.circle", order: 34) { ClearPanel(t).modifier(Questions(tools: t, router: t.router)) }
        ui.add(.tool, id: "stage-message", title: "Stage message", symbol: "person.wave.2", order: 35) { StageMessagePanel(t) }
        ui.add(.toolbar, id: "live-problems", title: "Problems", symbol: "exclamationmark.triangle", order: 900) { ProblemBadge(tools: t, problems: t.problems) }
        ui.add(.window, id: Router.windowID, title: "Live tools", symbol: "wand.and.rays", order: 40) { LiveToolsWindow(t) }
        ui.add(.settings, id: "live-tools", title: "Live tools", symbol: "wand.and.rays", order: 50) { LiveToolsSettingsPage(tools: t, settings: t.settings) }
        ui.addMenu("Actions", "Start all timers", key: "t", modifiers: [.command, .control]) { t.engine.allTimers(.start) }
        ui.addMenu("Actions", "Stop all timers", key: "t", modifiers: [.command, .control, .shift]) { t.engine.allTimers(.stop) }
        ui.addMenu("Actions", "Reset all timers") { t.engine.allTimers(.reset) }
        ui.addMenu("Actions", "Clear stage message") { context.commands.run(.stageMessage("")) }
        for (i, e) in [("Timers", "timers"), ("Messages", "messages"), ("Props", "props"), ("Macros", "macros"), ("Clear groups", "clear-groups"), ("Stage message", "stage-message")].enumerated() {
            ui.addMenu("View", e.0, key: "\(i + 4)", modifiers: [.command, .control]) { [weak ui] in ui?.mode = "show"; ui?.tool = e.1 }
        }
        ui.addMenu("Actions", "Edit live tools…", key: "l", modifiers: [.command, .control]) { t.router.open() }
    }
}
