import SwiftUI
import Core
import Render
import ProFormat

/// Everything that comes into the workspace or leaves it: ProPresenter, texts, documents, bundles, Bibles, missing media, backups.
@MainActor public final class InterchangeModule: FeatureModule {
    public static let title = "Interchange"
    private var model: InterchangeModel?
    public init() {}
    public func activate(_ context: AppContext) {
        let m = InterchangeModel(context), ui = context.ui
        model = m
        _ = m.bible.look // verses on the screens wear it from the start
        ui.add(.mode, id: BibleModel.mode, title: "Bible", symbol: "book.closed", order: 3) { BiblePage(m) }
        ui.finders[BibleModel.mode] = { [weak m] in m?.bible.fields.focus(.words) }
        ui.add(.window, id: InterchangeModel.window, title: "Import and export", symbol: "arrow.left.arrow.right", order: 90) { InterchangeWindow(model: m) }
        ui.add(.settings, id: "interchange", title: "Import and backups", symbol: "arrow.left.arrow.right", order: 80) { InterchangeSettingsPage(model: m) }
        ui.addMenu("Edit", "Select Bible Verses", key: "a", modifiers: [.command, .shift]) { let here = context.ui.mode == BibleModel.mode; context.ui.mode = BibleModel.mode; m.bible.gather(!here || m.bible.picks == nil) }
        ui.addMenu("File", "Import from ProPresenter…") { m.open(.proPresenter) }
        ui.addMenu("File", "New from Pasted Text…", key: "v", modifiers: [.command, .shift]) { m.open(.text) }
        ui.addMenu("File", "Import Files…", key: "i", modifiers: [.command, .shift]) { m.open(.files); if m.files.isEmpty { Task { await m.chooseFiles() } } }
        ui.addMenu("File", "Export Presentation…", key: "e", modifiers: [.command, .shift]) {
            m.exports.usesPlaylist = false; if let u = context.documents.current?.url { m.exports.chosen = [u.standardizedFileURL] }
            m.open(.export)
        }
        ui.addMenu("File", "Export Playlist…") { m.exports.usesPlaylist = true; m.open(.export) }
        ui.addMenu("File", "Find Missing Media…") { m.open(.media) }
        ui.addMenu("File", "Back Up Now") { m.open(.backups); m.backUpNow() }
        ui.addMenu("File", "Restore from Backup…") { m.open(.backups) }
        if let p = Launch.option("--page").flatMap(InterchangeModel.Page.init(rawValue:)) { m.page = p }
        if Launch.option("--snapshot") == nil {
            m.backups.start()
            // The text is read before anyone asks for it.
            Task { try? await Task.sleep(for: .seconds(2)); await m.bible.start() }
        }
    }
}
