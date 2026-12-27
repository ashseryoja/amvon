import AppKit
import Combine
import SwiftUI
import UniformTypeIdentifiers
import Core
import ProFormat
import Render

/// A task the user is waiting for: progress while it runs, a report afterwards.
@MainActor final class Job: ObservableObject {
    @Published private(set) var progress: Progress?
    @Published var report: Report?
    private var task: Task<Void, Never>?
    private var shown = Date.distantPast
    var isRunning: Bool { task != nil }
    func run(_ text: String, _ work: @escaping @MainActor (Job) async -> Report?) {
        guard task == nil else { return }
        report = nil; progress = Progress(text)
        task = Task { let r = await work(self); task = nil; progress = nil; report = r }
    }
    func show(_ p: Progress) {
        guard task != nil, p.text != progress?.text || Date().timeIntervalSince(shown) > 0.05 else { return }
        shown = Date(); progress = p
    }
    /// For work done elsewhere.
    nonisolated var reporter: @Sendable (Progress) -> Void { { [weak self] p in Task { @MainActor in self?.show(p) } } }
    func cancel() { task?.cancel() }
}
struct ThemeInfo: Identifiable, Sendable { var name: String, slides: [(id: String, name: String)]; var id: String { name } }

/// State shared by the windows, menus and settings of this module.
@MainActor final class InterchangeModel: ObservableObject {
    static let window = "interchange", bibleWindow = "bible"
    enum Page: String, CaseIterable, Identifiable {
        case proPresenter = "propresenter", text, files, export, media, backups
        var id: String { rawValue }
        var title: String { switch self { case .proPresenter: "From ProPresenter"; case .text: "Paste text"; case .files: "Files"; case .export: "Export"; case .media: "Missing media"; case .backups: "Backups" } }
        var symbol: String { switch self { case .proPresenter: "tray.and.arrow.down"; case .text: "text.badge.plus"; case .files: "folder"; case .export: "square.and.arrow.up"; case .media: "photo.badge.exclamationmark"; case .backups: "clock.arrow.circlepath" } }
    }
    let context: AppContext, settings: Store<InterchangeSettings>, shelf: BibleShelf, backups: BackupKeeper
    @Published var page = Page.proPresenter
    @Published private(set) var themes: [ThemeInfo] = []
    // What was entered stays while the user looks at another page.
    @Published var draft = TextDraft()
    @Published var files: [URL] = []
    @Published var exports = ExportChoice()
    private(set) lazy var source = SourceModel(self)
    private(set) lazy var media = MediaModel(self)
    private(set) lazy var bible = BibleModel(self)
    private let jobs = Dictionary(uniqueKeysWithValues: Page.allCases.map { ($0, Job()) })
    private var bag: Set<AnyCancellable> = []
    var ws: Workspace { context.workspace }

    init(_ c: AppContext) {
        context = c
        settings = Store(c.workspace.root.appendingPathComponent("Settings/interchange.json"), defaults: [InterchangeSettings()])
        if settings.items.isEmpty { settings.items = [InterchangeSettings()] }
        shelf = BibleShelf(c.workspace); backups = BackupKeeper(c, settings: settings, shelf: shelf)
        settings.objectWillChange.merge(with: shelf.objectWillChange, c.workspace.objectWillChange).receive(on: RunLoop.main).sink { [weak self] in self?.objectWillChange.send() }.store(in: &bag)
    }
    func job(_ p: Page) -> Job { jobs[p]! }
    var options: InterchangeSettings { get { settings.items.first ?? InterchangeSettings() } set { settings.items = [newValue] } }
    func bind<T>(_ k: WritableKeyPath<InterchangeSettings, T>) -> Binding<T> { Binding { self.options[keyPath: k] } set: { self.options[keyPath: k] = $0; self.objectWillChange.send() } }
    func open(_ p: Page) { page = p; context.ui.openWindow(Self.window) }

    /// Libraries new presentations may go into: never those inside a ProPresenter folder.
    var libraries: [String] { ws.libraries.filter { !ProPresenterSource.contains($0.url) }.map(\.name) }
    var library: String { let all = libraries; return all.contains(options.library) ? options.library : all.first ?? "Default" }
    /// The theme slide the main screen uses in the live Look.
    var lookTheme: ThemeReference? { ws.screens.items.first { !$0.isStage }.flatMap { context.look.screen($0.id).theme } }
    func loadThemes() async {
        let ws = ws, names = ws.themeNames(), folder = ws.themesURL
        themes = await Task.detached(priority: .userInitiated) {
            names.compactMap { n in (try? Data(contentsOf: folder.appendingPathComponent(n).appendingPathComponent("Theme"))).flatMap { try? ProTheme(data: $0) }.map { ThemeInfo(name: n, slides: $0.slides.enumerated().map { ($1.id, $1.name.isEmpty ? "Slide \($0 + 1)" : $1.name) }) } }
        }.value
    }
    func title(_ r: ThemeReference?) -> String? {
        guard let r else { return nil }
        guard let t = themes.first(where: { $0.name == r.theme }), let s = t.slides.first(where: { $0.id == r.slideID }) else { return themes.isEmpty ? (r.theme as NSString).lastPathComponent : nil }
        return t.slides.count > 1 ? "\((t.name as NSString).lastPathComponent) · \(s.name)" : (t.name as NSString).lastPathComponent
    }
    func openInShow(_ u: URL) {
        guard let d = try? context.documents.document(u) else { return }
        context.documents.current = d; context.ui.mode = "show"; context.ui.openWindow("main")
    }

    // MARK: Choosing files. The panels do not block anything that runs on air.
    func choose(_ title: String, button: String = "Choose", extensions: [String] = [], folders: Bool = false, files: Bool = true, many: Bool = false, at start: URL? = nil) async -> [URL] {
        let p = NSOpenPanel()
        p.message = title; p.prompt = button; p.canChooseFiles = files; p.canChooseDirectories = folders; p.canCreateDirectories = folders && !files; p.allowsMultipleSelection = many; p.directoryURL = start
        p.allowedContentTypes = files ? extensions.compactMap { UTType(filenameExtension: $0) } : []
        return await p.begin() == .OK ? p.urls : []
    }
    func save(_ name: String, _ ext: String) async -> URL? {
        let p = NSSavePanel()
        p.nameFieldStringValue = FileName.safe(name) + "." + ext; p.allowedContentTypes = [UTType(filenameExtension: ext) ?? .data]; p.canCreateDirectories = true; p.isExtensionHidden = false
        return await p.begin() == .OK ? p.url : nil
    }
    func chooseFiles() async {
        let ext = TextImport.extensions + ["pptx", "ppsx", "pdf", "pro", "zip", "usfm", "sfm", "osis", "xml", "spb", "db3"] + Bundles.extensions + PictureImport.extensions
        add(await choose("Choose texts, slides, PDFs, pictures, presentations or bundles", extensions: ext, folders: true, many: true))
    }
    func add(_ urls: [URL]) {
        guard !urls.isEmpty else { return }
        let old = Set(files.map(\.standardizedFileURL))
        files += FileImporter.expand(urls).filter { !old.contains($0.standardizedFileURL) }
        job(.files).report = nil
    }
    func importFiles() {
        var o = FileImporter.Options(library: library); o.lyrics = options.lyrics; o.theme = options.lyricTheme; o.powerPoint = options.powerPoint; o.fills = options.fillsPictures; o.policy = options.filePolicy
        let list = files
        job(.files).run("Reading") { [self] j in
            let r = await FileImporter.run(list, options: o, context: context, shelf: shelf, progress: j.reporter)
            if !r.cancelled { files = [] }
            return r
        }
    }
    func createFromText() {
        let d = draft, deck = d.deck(options.lyrics), b = DeckBuilder(theme: ws.themeSlide(options.lyricTheme), groups: ws.groupColors.items), name = d.name(deck), lib = library
        guard deck.slideCount > 0 else { return }
        job(.text).run("Making slides") { [self] _ in
            var r = Report("New presentation")
            do {
                let u = try ws.add(b.presentation(name, deck: deck), to: lib)
                r.add(.done, "“\(u.deletingPathExtension().lastPathComponent)”", "\(plural(deck.slideCount, "slide")) in “\(lib)”."); r.opens = u; r.location = u; draft = TextDraft()
            } catch { r.add(.failed, name, error.localizedDescription) }
            return r
        }
    }
    func startExport() {
        let playlist = exports.usesPlaylist ? ws.playlists.items.first { $0.id == exports.playlist } : nil, o = options.export
        let songs = playlist.map(ExportRun.songs) ?? exports.songs(ws).map { ExportRun.Song($0) }, theme = lookTheme
        guard !songs.isEmpty else { return }
        let name = playlist?.name ?? (songs.count == 1 ? songs[0].url.deletingPathExtension().lastPathComponent : "Presentations")
        Task {
            var target: URL?
            if let e = ExportRun.singleFile(o.format, songs: songs.count, isPlaylist: playlist != nil) { target = await save(name, e) } else { target = await choose("Choose a folder for the exported files", button: "Export", folders: true, files: false).first }
            guard let target else { return }
            job(.export).run("Exporting") { [self] j in await ExportRun.run(songs, playlist: playlist, options: o, theme: theme, to: target, context: context, progress: j.reporter) }
        }
    }
    func backUpNow() {
        job(.backups).run("Saving everything") { [self] j in
            do { let b = try await backups.make(.manual, progress: j.reporter); var r = Report("Backup"); r.add(.done, b.url.lastPathComponent, "\(plural(b.manifest.presentations, "presentation")), \(b.size)."); r.location = b.url; return r }
            catch is CancellationError { return nil } catch { var r = Report("Backup"); r.add(.failed, "The backup was not made", error.localizedDescription); return r }
        }
    }
}
extension BackupFile { var size: String { ByteCountFormatter.string(fromByteCount: bytes, countStyle: .file) } }

/// Text being turned into slides.
struct TextDraft: Equatable {
    var title = "", text = "", second = ""
    func deck(_ o: LyricOptions) -> LyricDeck { LyricParser.parse(text, second: second, options: o) }
    func name(_ d: LyricDeck) -> String {
        let t = title.trimmingCharacters(in: .whitespacesAndNewlines); if !t.isEmpty { return t }
        return d.title ?? d.sections.first?.slides.first?.first { !$0.isEmpty }?.components(separatedBy: .newlines).first.map { String($0.prefix(60)) } ?? "Untitled"
    }
}
struct ExportChoice: Equatable {
    var usesPlaylist = false, playlist: UUID?, chosen: Set<URL> = [], search = ""
    @MainActor func songs(_ ws: Workspace) -> [URL] { ws.libraries.flatMap(ws.presentations).filter { chosen.contains($0.standardizedFileURL) } }
}
/// For development and snapshots: `--page <id>` and `--query <text, file or folder>` open a page in a given state, `--run` also presses its main button.
enum Launch {
    static let runs = CommandLine.arguments.contains("--run")
    static func option(_ n: String) -> String? { let a = CommandLine.arguments; return a.firstIndex(of: n).flatMap { a.indices.contains($0 + 1) ? a[$0 + 1] : nil } }
}
