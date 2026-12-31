import Foundation
import Combine
import ProFormat

@MainActor public final class Workspace: ObservableObject {
    public let root: URL
    public let playlists: Store<Playlist>, media: Store<MediaPlaylist>, timers: Store<TimerSpec>, props: Store<PropSpec>
    public let macros: Store<MacroSpec>, clearGroups: Store<ClearGroupSpec>, screens: Store<ScreenSpec>, looks: Store<LookSpec>, masks: Store<MaskSpec>
    public let stageLayouts: Store<StageLayoutSpec>, groupColors: Store<NamedColor>, slideLabels: Store<NamedColor>, externalLibraries: Store<URL>, mediaRules: Store<MediaRules>
    /// Every list of settings that is saved in the workspace, also those of the modules. Quitting and backups go through it.
    public private(set) var lists: [any SavedList] = []
    @Published public private(set) var libraries: [Library] = []
    public var librariesURL: URL { root.appendingPathComponent("Libraries") }
    public var themesURL: URL { root.appendingPathComponent("Themes") }
    public var mediaURL: URL { root.appendingPathComponent("Media") }
    public var backupsURL: URL { root.appendingPathComponent("Backups") }

    public static var defaultRoot: URL {
        FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("Amvon/Workspaces/Main")
    }
    public convenience init() { self.init(root: Workspace.defaultRoot) }
    public init(root: URL) {
        self.root = root
        func f(_ n: String) -> URL { root.appendingPathComponent("Settings/\(n).json") }
        playlists = Store(f("playlists")); media = Store(f("media")); timers = Store(f("timers")); props = Store(f("props"))
        macros = Store(f("macros")); masks = Store(f("masks")); externalLibraries = Store(f("external-libraries")); mediaRules = Store(f("media-rules"))
        clearGroups = Store(f("clear-groups"), defaults: [ClearGroupSpec(name: "All", layers: Set(OutputLayer.allCases).subtracting([.mask]))])
        screens = Store(f("screens"), defaults: [ScreenSpec(name: "Main"), ScreenSpec(name: "Stage", isStage: true)])
        looks = Store(f("looks"), defaults: [LookSpec(name: "Default")])
        stageLayouts = Store(f("stage-layouts"))
        groupColors = Store(f("groups"), defaults: Self.defaultGroups)
        slideLabels = Store(f("labels"))
        for u in [librariesURL.appendingPathComponent("Default"), themesURL, mediaURL, backupsURL] { try? FileManager.default.createDirectory(at: u, withIntermediateDirectories: true) }
        lists = [playlists, media, timers, props, macros, clearGroups, screens, looks, masks, stageLayouts, groupColors, slideLabels, externalLibraries, mediaRules]
        // Defaults get fresh identifiers; persist them once so references stay valid.
        screens.save(); looks.save(); clearGroups.save()
        reloadLibraries()
    }
    /// A list of a module, kept beside the others as `name`.json and saved with them.
    public func list<T: Codable & Equatable>(_ name: String, defaults: [T] = []) -> Store<T> {
        let s = Store<T>(root.appendingPathComponent("Settings/\(name).json"), defaults: defaults); s.onTrouble = onTrouble; lists.append(s); return s
    }
    public func saveLists() { lists.forEach { $0.save() } }
    var onTrouble: ((String, URL?) -> Void)? { didSet { lists.forEach { $0.onTrouble = onTrouble } } }
    public func reloadLibraries() {
        let own = ((try? FileManager.default.contentsOfDirectory(at: librariesURL, includingPropertiesForKeys: [.isDirectoryKey], options: .skipsHiddenFiles)) ?? [])
            .filter(\.hasDirectoryPath).map { Library(name: $0.lastPathComponent, url: $0) }
        let external = externalLibraries.items.filter { FileManager.default.fileExists(atPath: $0.path) }.map { Library(name: $0.lastPathComponent, url: $0, isExternal: true) }
        libraries = (own + external).sorted { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
    }
    public func presentations(in library: Library) -> [URL] {
        ((try? FileManager.default.contentsOfDirectory(at: library.url, includingPropertiesForKeys: nil, options: .skipsHiddenFiles)) ?? [])
            .filter { $0.pathExtension.lowercased() == "pro" }.sorted { $0.lastPathComponent.localizedStandardCompare($1.lastPathComponent) == .orderedAscending }
    }
    /// Theme name is its path below Themes, for example "Lyrics/Lower third".
    public func theme(_ name: String) -> ProTheme? {
        (try? Data(contentsOf: themesURL.appendingPathComponent(name).appendingPathComponent("Theme"))).flatMap { try? ProTheme(data: $0) }
    }
    public func themeNames() -> [String] {
        // Relative paths, because the absolute ones change their beginning when the folder is reached through a link.
        guard let e = FileManager.default.enumerator(atPath: themesURL.path) else { return [] }
        return e.compactMap { ($0 as? String).flatMap { $0.hasSuffix("/Theme") ? String($0.dropLast(6)) : nil } }.sorted()
    }
    public func themeSlide(_ ref: ThemeReference?) -> ProSlide? { ref.flatMap { r in theme(r.theme)?.slides.first { $0.id == r.slideID }?.slide } }

    static let defaultGroups: [NamedColor] = [
        .init("Verse 1", .init(0.13, 0.55, 0.60), key: "A"), .init("Verse 2", .init(0.11, 0.47, 0.52), key: "S"), .init("Verse 3", .init(0.09, 0.39, 0.44), key: "D"),
        .init("Chorus", .init(0.82, 0.42, 0.20), key: "C"), .init("Chorus 2", .init(0.70, 0.34, 0.16), key: "X"), .init("Bridge", .init(0.47, 0.36, 0.72), key: "B"),
        .init("Pre-chorus", .init(0.72, 0.36, 0.55), key: "P"), .init("Intro", .init(0.62, 0.58, 0.24), key: "I"), .init("Ending", .init(0.42, 0.45, 0.50), key: "E"), .init("Blank", .init(0.2, 0.2, 0.22)),
    ]
}
