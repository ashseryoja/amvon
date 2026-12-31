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
    }
    public func finish() { model?.outputs.closeSignals() }
}
