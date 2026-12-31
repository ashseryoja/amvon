import SwiftUI
import Combine
import ProFormat

/// Supplies pictures for the media and video-input layers. Implemented by MediaAudio; every output asks for its own layer.
@MainActor public protocol MediaSurfaceProvider: AnyObject {
    func makeLayer(for media: LiveMedia) -> CALayer?
    func makeLayer(forInput id: UUID) -> CALayer?
    /// Cameras lie under the media, as in ProPresenter. An input that says so here lies over it, under the words.
    func isInFront(input id: UUID) -> Bool
}
public extension MediaSurfaceProvider { func isInFront(input id: UUID) -> Bool { false } }

/// Everything Amvon plays, handed on while it plays. Implemented by MediaAudio for outputs that carry sound.
public protocol SoundSource: AnyObject, Sendable {
    /// `receive` gets interleaved stereo at 48 kHz on a thread of the source, for as long as somebody keeps the returned object.
    func listen(_ receive: @escaping @Sendable ([Float]) -> Void) -> AnyObject
}

/// Shared services handed to every module.
@MainActor public final class AppContext: ObservableObject {
    public let workspace: Workspace
    public let documents: DocumentStore
    public let live = LiveState()
    public private(set) lazy var commands = CommandCenter(self)
    public let ui = UIRegistry()
    public weak var mediaSurfaces: MediaSurfaceProvider?
    public weak var playback: PlaybackController?
    public weak var sound: SoundSource?
    /// Opens the full slide editor on a slide kept outside presentations, such as a prop or a mask. `save` runs after every change. Set by EditorUI.
    public var editSlide: ((_ title: String, _ slide: ProSlide, _ save: @escaping (ProSlide) -> Void) -> Void)?
    /// Opens the small window in which the words of one slide are fixed, over the place where that slide lies on this Mac's screen. It keeps to `room`, the slides, so that nothing beside them is covered. Set by EditorUI.
    public var quickEdit: ((_ cue: String, _ document: PresentationDocument, _ place: CGRect, _ room: CGRect, _ window: NSWindow) -> Void)?
    public let didShow = PassthroughSubject<(PresentationDocument, ProCue), Never>()
    /// Sent when next/previous runs past a presentation; the value is the direction. Playlists use it to continue.
    public let reachedEnd = PassthroughSubject<Int, Never>()
    /// Sent right before everything is saved: what is still being typed goes to its place now.
    public let willSave = PassthroughSubject<Void, Never>()
    /// Undo of the main window. Playlists and media take part through `undo.lists`.
    public let undo = UndoHub()
    public init(workspace: Workspace) {
        self.workspace = workspace; documents = DocumentStore(backups: workspace.backupsURL); live.lookID = workspace.looks.items.first?.id
        let notices = ui.notices
        workspace.onTrouble = { [weak notices] text, file in notices?.post(text, button: file == nil ? nil : "Show in Finder") { if let file { NSWorkspace.shared.activateFileViewerSelecting([file]) } } }
        documents.onFailure = { [weak self] d, why in self?.ui.notices.post("“\(d.url.deletingPathExtension().lastPathComponent)” is not saved. \(why)", button: self?.documents.current === d ? nil : "Open it") { self?.documents.current = d; self?.ui.mode = "show" } }
    }
    /// Writes every presentation and every list. Answers with the presentations that could not be saved.
    @discardableResult public func saveAll() -> [PresentationDocument] { willSave.send(); defer { workspace.saveLists() }; return documents.saveAll() }
    public var look: LookSpec { live.editedLook.flatMap { $0.id == live.lookID ? $0 : nil } ?? workspace.looks.items.first { $0.id == live.lookID } ?? workspace.looks.items.first ?? LookSpec(name: "Default") }

    /// Finds the file behind a media reference: its stored path first, then the workspace media folder by name.
    public func resolve(_ url: URL?) -> URL? {
        guard let url else { return nil }
        if !url.isFileURL || FileManager.default.fileExists(atPath: url.path) { return url }
        let local = workspace.mediaURL.appendingPathComponent(url.lastPathComponent)
        return FileManager.default.fileExists(atPath: local.path) ? local : nil
    }
    /// The place to link a file from that was just added; see `Workspace.home`. Says so when it cannot be used.
    public func take(_ url: URL, passing: Bool = false) -> URL? {
        do { return try workspace.home(for: url, passing: passing) }
        catch { ui.notices.post("“\(url.lastPathComponent)” could not be added. \(error.localizedDescription)"); return nil }
    }
    /// A file that was just added, as an item to play or to put on a slide.
    public func mediaItem(adding url: URL) -> MediaItem? { MediaItem.Kind.of(url) == nil ? nil : take(url).flatMap(MediaItem.init(file:)) }
    public func mediaItem(_ m: ProMedia) -> MediaItem? {
        guard let url = resolve(m.url) else { return nil }
        let kind: MediaItem.Kind = m.content == .audio ? .audio : m.content == .video ? .video : .image
        return MediaItem(name: url.deletingPathExtension().lastPathComponent, path: url.path, kind: kind)
    }
}

/// One area of responsibility. `activate` registers command handlers, views and menu items.
@MainActor public protocol FeatureModule: AnyObject {
    static var title: String { get }
    init()
    func activate(_ context: AppContext)
    /// Called before the app quits, after everything was saved: ends what still runs.
    func finish()
}
public extension FeatureModule { func finish() {} }

/// Where modules place their interface. The app shell only lays these out.
@MainActor public final class UIRegistry: ObservableObject {
    public enum Slot: String, CaseIterable, Sendable { case mode, sidebar, bottom, preview, transport, tool, settings, window, toolbar, center, menuBar }
    /// The setting that shows the icon in the menu bar of the Mac, on unless switched off.
    public nonisolated static let menuBarKey = "showsInMenuBar"
    public struct Entry: Identifiable { public let id: String; public let slot: Slot; public let title: String; public let symbol: String; public let order: Int; public let view: () -> AnyView }
    public struct MenuItem: Identifiable { public fileprivate(set) var id: String; public let menu: String; public let title: String; public let key: String; public let modifiers: NSEvent.ModifierFlags; public let action: () -> Void
        /// Asked when the menu opens: whether it can do something now, and what it is called now. Nil: always, and as `title` says.
        public var isEnabled: (() -> Bool)?, titleNow: (() -> String)?
    }
    /// Messages for the operator. Watched only by the view that shows them.
    public let notices = Notices()
    @Published public private(set) var entries: [Entry] = []
    @Published public private(set) var menuItems: [MenuItem] = []
    /// Selected main mode: "show", "edit", "bible" or "browser", which takes the place of the slides and leaves the panels around them.
    @Published public var mode = "show"
    @Published public var tool: String?
    private var toolKept: AnyCancellable?
    /// Goes back to the tool that was open last, and remembers every other one that is chosen.
    public func keepTool(in d: UserDefaults = .standard) {
        if tool == nil { tool = d.string(forKey: "tool") }
        toolKept = $tool.dropFirst().removeDuplicates().sink { d.set($0, forKey: "tool") }
    }
    /// What ⌘F does in a mode that has something of its own to search, by its id. Elsewhere it looks for songs.
    public var finders: [String: () -> Void] = [:]
    /// Set by the shell; opens a `.window` entry by id.
    public var openWindow: (String) -> Void = { _ in }
    /// The page of the settings window that is open, by its id.
    @Published public var settingsPage: String?
    public func openSettings(_ page: String) { settingsPage = page; openWindow("settings") }
    public func add<V: View>(_ slot: Slot, id: String, title: String, symbol: String, order: Int = 100, @ViewBuilder view: @escaping () -> V) {
        entries.removeAll { $0.id == id && $0.slot == slot }
        entries.append(Entry(id: id, slot: slot, title: title, symbol: symbol, order: order, view: { AnyView(view()) }))
        entries.sort { ($0.order, $0.title) < ($1.order, $1.title) }
    }
    public func addMenu(_ menu: String, _ title: String, key: String = "", modifiers: NSEvent.ModifierFlags = .command, action: @escaping () -> Void) {
        menuItems.append(MenuItem(id: menu + "/" + title, menu: menu, title: title, key: key, modifiers: modifiers, action: action))
    }
    /// An item that is grey while there is nothing for it to do, or whose name follows what goes on.
    public func addMenu(_ menu: String, _ title: String, key: String = "", modifiers: NSEvent.ModifierFlags = .command, titleNow: (() -> String)? = nil, isEnabled: (() -> Bool)?, action: @escaping () -> Void) {
        menuItems.append(MenuItem(id: menu + "/" + title, menu: menu, title: title, key: key, modifiers: modifiers, action: action, isEnabled: isEnabled, titleNow: titleNow))
    }
    /// Replaces the items `owner` added to a menu before, for menus built from the user's own lists such as clear groups.
    public func setMenu(_ menu: String, owner: String, _ items: [(title: String, key: String, modifiers: NSEvent.ModifierFlags, action: () -> Void)]) {
        put(items.map { MenuItem(id: "", menu: menu, title: $0.title, key: $0.key, modifiers: $0.modifiers, action: $0.action) }, into: menu, owner)
    }
    /// The same for items that are grey while there is nothing for them to do.
    public func setMenu(_ menu: String, owner: String, items: [(title: String, key: String, modifiers: NSEvent.ModifierFlags, isEnabled: () -> Bool, action: () -> Void)]) {
        put(items.map { MenuItem(id: "", menu: menu, title: $0.title, key: $0.key, modifiers: $0.modifiers, action: $0.action, isEnabled: $0.isEnabled) }, into: menu, owner)
    }
    private func put(_ items: [MenuItem], into menu: String, _ owner: String) {
        let prefix = "\(owner)>\(menu)/"
        menuItems = menuItems.filter { !$0.id.hasPrefix(prefix) } + items.enumerated().map { n, i in var i = i; i.id = prefix + "\(n)"; return i }
    }
    public func entries(_ slot: Slot) -> [Entry] { entries.filter { $0.slot == slot } }
}
