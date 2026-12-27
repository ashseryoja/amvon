import SwiftUI
import Combine
import Core
import Render
import ProFormat

/// Everything the views of this module share.
@MainActor final class LiveTools: ObservableObject {
    let context: AppContext, settings: LiveToolsSettings, problems: Problems, engine: LiveEngine, macros: MacroRunner, shortcuts: ShortcutCenter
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
    }
}
