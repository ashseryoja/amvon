import AppKit
import Core
import ProFormat
import Render
import SwiftUI

@MainActor public final class ShowUIModule: FeatureModule {
    public static let title = "ShowUI"
    private var keys: ShowKeys?
    private(set) var model: ShowModel?
    public init() {}
    public func activate(_ context: AppContext) {
        let model = ShowModel(context), library = model.library, advance = AutoAdvance(context)
        self.model = model; keys = ShowKeys(model)
        let ui = context.ui, ws = context.workspace
        ui.add(.mode, id: "show", title: "Show", symbol: "play.rectangle", order: 1) { ShowView(model: model, advance: advance) }
        ui.add(.sidebar, id: "library", title: "Library", symbol: "books.vertical", order: 1) { Sidebar(library: library, show: model) }
        ui.add(.preview, id: "preview", title: "Preview", symbol: "display", order: 1) { PreviewPanel(model: model) }
        ui.add(.menuBar, id: "screen", title: "Screen", symbol: "display", order: 10) { PreviewPanel(model: model, showsSlide: true) }
        ui.add(.settings, id: "general", title: "General", symbol: "gearshape", order: 1) { GeneralSettings(model: model) }
        ui.add(.settings, id: "groups", title: "Groups", symbol: "square.grid.3x1.below.line.grid.1x2", order: 2) { NamedColorSettings(store: ws.groupColors, hint: "Offered when you group slides. A key shows the first slide of its group.", hasKeys: true, noun: "group") }
        ui.add(.settings, id: "labels", title: "Slide labels", symbol: "tag", order: 3) { NamedColorSettings(store: ws.slideLabels, hint: "Offered in the label menu of a slide.", hasKeys: false, noun: "label") }
        addMenus(ui, context, model, library, advance)
    }
    private func addMenus(_ ui: UIRegistry, _ context: AppContext, _ model: ShowModel, _ library: LibraryModel, _ advance: AutoAdvance) {
        /// Acts on the open presentation, or beeps when there is none.
        func open(_ f: @escaping (URL) -> Void) -> () -> Void { { if let u = model.document?.url { f(u) } else { NSSound.beep() } } }
        /// Acts on the selected slides, but only while the operator works with slides: not while typing and not in another mode.
        func slides(_ f: @escaping (Set<String>) -> Void) -> () -> Void { { let ids = model.targets(); if ids.isEmpty || !model.hasFocus { NSSound.beep() } else { f(ids) } } }
        ui.addMenu("File", "New Presentation…", key: "n") { library.newPresentation() }
        ui.addMenu("File", "New Playlist…", key: "N", modifiers: [.command, .shift]) { library.newPlaylist() }
        ui.addMenu("File", "New Library…", key: "n", modifiers: [.command, .option]) { library.newLibrary() }
        ui.addMenu("File", "Add Library Folder…") { library.addFolder() }
        ui.addMenu("File", "Rename Presentation…", action: open(library.rename))
        ui.addMenu("File", "Duplicate Presentation", action: open { library.duplicate([$0]) })
        ui.addMenu("File", "Save a Copy", key: "S", modifiers: [.command, .shift], action: open { _ in model.saveCopy() })
        ui.addMenu("File", "Show in Finder", action: open { library.reveal([$0]) })
        ui.addMenu("File", "Move Presentation to Trash…", action: open { library.trash([$0]) })
        ui.addMenu("Edit", "Find Songs and Words", key: "f") { if let find = ui.finders[ui.mode] { find(); return }; ui.mode = "show"; DispatchQueue.main.async { library.focusSearch.send() } }
        ui.addMenu("Edit", "Filter Library by Name", key: "f", modifiers: [.command, .option]) {
            guard library.library != nil else { NSSound.beep(); return }
            ui.mode = "show"; library.query = ""; DispatchQueue.main.async { library.focusFilter.send() }
        }
        ui.addMenu("Presentation", "Next Slide", key: "\u{F703}", modifiers: [.command, .control]) { if ui.mode == "bible" { context.commands.run(.nextSlide) } else { model.step(1) } }
        ui.addMenu("Presentation", "Previous Slide", key: "\u{F702}", modifiers: [.command, .control]) { if ui.mode == "bible" { context.commands.run(.previousSlide) } else { model.step(-1) } }
        ui.addMenu("Presentation", "Show Selected Slide", key: "\r") { if model.hasFocus { model.showSelected() } else { NSSound.beep() } }
        ui.addMenu("Presentation", "Show Selected Slide as Announcement", key: "\r", modifiers: [.command, .shift]) { if model.hasFocus { model.showSelected(asAnnouncement: true) } else { NSSound.beep() } }
        ui.addMenu("Presentation", "Switch Between Main Slides and Announcements", key: "a", modifiers: [.command, .control]) { if let d = model.document { library.setAnnouncement(!model.announces, [d.url]) } else { NSSound.beep() } }
        ui.addMenu("Presentation", "Quick Edit", key: "e") { model.quickEdit() }
        ui.addMenu("Presentation", "Add Slide", key: "a", modifiers: [.command, .option]) { model.addSlide() }
        ui.addMenu("Presentation", "Duplicate Slides", key: "d", action: slides(model.duplicate))
        ui.addMenu("Presentation", "Enable or Disable Slides", key: "e", modifiers: [.command, .control], action: slides(model.toggleEnabled))
        ui.addMenu("Presentation", "Delete Slides", action: slides(model.delete))
        ui.addMenu("Presentation", "Edit Arrangements", key: "r", modifiers: [.command, .control]) { ui.mode = "show"; model.showsArrangements.toggle() }
        ui.addMenu("Presentation", "Auto-advance…", action: open { _ in model.present(.advance(model.targets())) })
        ui.addMenu("Presentation", "Pause or Resume Auto-advance") { advance.isPaused.toggle() }
        ui.addMenu("View", "Slides as Grid", key: "1", modifiers: [.command, .control]) { model.options.style = .grid }
        ui.addMenu("View", "Slides as List", key: "2", modifiers: [.command, .control]) { model.options.style = .list }
        ui.addMenu("View", "Slides as Text", key: "3", modifiers: [.command, .control]) { model.options.style = .text }
        ui.addMenu("View", "Larger Slides", key: "+") { if model.hasFocus { model.options.size = min(model.options.size * 1.2, 520) } else { NSSound.beep() } }
        ui.addMenu("View", "Smaller Slides", key: "-") { if model.hasFocus { model.options.size = max(model.options.size / 1.2, 120) } else { NSSound.beep() } }
        func key(_ n: Int) -> String { String(UnicodeScalar(UInt32(NSF1FunctionKey + n - 1))!) }
        ui.addMenu("Actions", "Clear Everything", key: key(1), modifiers: []) { context.commands.run(.clearAll) }
        for t in ClearTarget.all { ui.addMenu("Actions", "Clear \(t.title)", key: t.key.map(key) ?? "", modifiers: []) { context.commands.run(.clear(t.layer)) } }
    }
}
