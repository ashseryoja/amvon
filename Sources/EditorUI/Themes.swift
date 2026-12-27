import AppKit
import Combine
import Core
import ProFormat
import Render

/// Theme files of the workspace: each is a folder with one file named `Theme`, in the same format ProPresenter uses.
@MainActor final class ThemeStore: ObservableObject {
    let workspace: Workspace
    @Published private(set) var names: [String] = []
    @Published var error: String?
    init(_ w: Workspace) { workspace = w; reload() }
    func reload() { names = workspace.themeNames() }
    private func folder(_ n: String) -> URL { workspace.themesURL.appendingPathComponent(n) }
    func file(_ n: String) -> URL { folder(n).appendingPathComponent("Theme") }

    /// A name that is free and safe as a path. Slashes make folders.
    func free(_ wanted: String) -> String {
        let clean = wanted.split(separator: "/").map { $0.trimmingCharacters(in: .whitespaces).replacingOccurrences(of: ":", with: "-") }.filter { !$0.isEmpty && !$0.hasPrefix(".") }.joined(separator: "/"), base = clean.isEmpty ? "Theme" : clean
        if !FileManager.default.fileExists(atPath: folder(base).path) { return base }
        return (2...).lazy.map { "\(base) \($0)" }.first { !FileManager.default.fileExists(atPath: self.folder($0).path) }!
    }
    @discardableResult func create(_ wanted: String, _ theme: ProTheme? = nil) -> String? {
        let n = free(wanted)
        return run { try FileManager.default.createDirectory(at: folder(n), withIntermediateDirectories: true); try (theme ?? Self.starter()).encoded().write(to: file(n), options: .atomic) } ? n : nil
    }
    func duplicate(_ n: String) -> String? {
        let to = free(n + " copy")
        guard run({ try FileManager.default.createDirectory(at: folder(to).deletingLastPathComponent(), withIntermediateDirectories: true); try FileManager.default.copyItem(at: folder(n), to: folder(to)) }) else { return nil }
        // The copy's slides are its own, so Looks can tell them apart.
        if var t = workspace.theme(to) { t.slides = t.slides.map { var s = $0; s.slide = s.slide.withNewIdentity(); return s }; _ = run { try t.encoded().write(to: file(to), options: .atomic) } }
        return to
    }
    /// Looks and messages that use the theme follow its new name.
    func rename(_ n: String, to wanted: String) -> String? {
        guard wanted != n else { return n }
        // Only capitals changed: the disk takes both names for the same folder, so go through a third one.
        let sameFolder = wanted.caseInsensitiveCompare(n) == .orderedSame, to = sameFolder ? wanted : free(wanted)
        if sameFolder {
            let between = folder(n + " " + UUID().uuidString)
            guard run({ try FileManager.default.moveItem(at: folder(n), to: between); try FileManager.default.moveItem(at: between, to: folder(to)) }) else { return nil }
            follow(n, to); return to
        }
        guard run({ try FileManager.default.createDirectory(at: folder(to).deletingLastPathComponent(), withIntermediateDirectories: true); try FileManager.default.moveItem(at: folder(n), to: folder(to)) }) else { return nil }
        follow(n, to); return to
    }
    private func follow(_ n: String, _ to: String) {
        for i in workspace.looks.items.indices { for (id, s) in workspace.looks.items[i].screens where s.theme?.theme == n { workspace.looks.items[i].screens[id]?.theme?.theme = to } }
        for i in workspace.messages.items.indices where workspace.messages.items[i].themeSlide?.theme == n { workspace.messages.items[i].themeSlide?.theme = to }
    }
    func delete(_ n: String) { _ = run { try FileManager.default.trashItem(at: folder(n), resultingItemURL: nil) } }
    /// Where a theme is in use, for a warning before it goes.
    func uses(_ n: String) -> [String] { workspace.looks.items.filter { $0.screens.values.contains { $0.theme?.theme == n } }.map { "Look “\($0.name)”" } + workspace.messages.items.filter { $0.themeSlide?.theme == n }.map { "Message “\($0.name)”" } }
    private func run(_ f: () throws -> Void) -> Bool { do { try f(); error = nil; reload(); return true } catch { self.error = error.localizedDescription; return false } }

    /// Two plain slides to begin with: words in the middle, and words with a line below.
    static func starter() -> ProTheme {
        var t = ProTheme(); let size = ProSize(1920, 1080)
        func slide(_ name: String, _ e: [ProElement]) -> ProTheme.Slide { var s = ProSlide(size: size); s.drawsBackground = true; s.background = .black; s.elements = e; var r = ProTheme.Slide(raw: WireMessage()); r.slide = s; r.name = name; return r }
        func words(_ s: String, _ n: String, _ f: ProRect, _ z: Double) -> ProElement { var e = ProElement.text(s, frame: f, name: n, size: z); e.raw.set(4, int: 3); e.textScaling = .fontDown; return e }
        t.slides = [slide("Words", [words("Your words here", "Main", ProRect(120, 140, 1680, 800), 96)]),
                    slide("Two languages", [words("Your words here", "Main", ProRect(120, 140, 1680, 500), 96), words("Second language", "Translation", ProRect(120, 690, 1680, 250), 56)])]
        return t
    }
}

enum Themes {
    /// Writes a theme slide's look into slides of a presentation; all of them when `cues` is nil.
    @MainActor static func apply(_ theme: ProSlide, to doc: PresentationDocument, cues: [String]?) {
        let wanted = cues.map(Set.init)
        doc.step("Apply theme") { p in for i in p.cues.indices where wanted?.contains(p.cues[i].id) ?? true { if let s = p.cues[i].slide { p.cues[i].slide = SlideTools.apply(theme, to: s) } } }
    }
}

/// One theme open for editing. Saves by itself a moment after every change; the first save of a session leaves a backup.
@MainActor final class ThemeHost: ObservableObject, EditorHost {
    let name: String, undo = UndoManager(), canAddSlides = true, document: PresentationDocument? = nil
    private let url: URL, backups: URL
    @Published private(set) var theme: ProTheme
    private var disk: Data, saved = false, pending: DispatchWorkItem?
    @Published private(set) var error: String?
    var changes: AnyPublisher<Void, Never> { $theme.dropFirst().map { _ in () }.eraseToAnyPublisher() }
    init?(_ name: String, _ store: ThemeStore) {
        self.name = name; url = store.file(name); backups = store.workspace.backupsURL
        guard let d = try? Data(contentsOf: url), let t = try? ProTheme(data: d) else { return nil }
        disk = d; theme = t
    }
    var slides: [HostSlide] { theme.slides.map { HostSlide(id: $0.id, name: $0.name, slide: $0.slide, section: "", sectionID: "", color: nil) } }
    func slide(_ id: String) -> ProSlide? { theme.slides.first { $0.id == id }?.slide }
    func edit(_ action: String, _ f: (inout ProTheme) -> Void) { var t = theme; f(&t); if t != theme { put(t, action) } }
    private func put(_ t: ProTheme, _ action: String) {
        let old = theme
        undo.newStep(); undo.registerUndo(withTarget: self) { h in MainActor.assumeIsolated { h.put(old, action) } }; undo.setActionName(action)
        theme = t; pending?.cancel(); let w = DispatchWorkItem { [weak self] in MainActor.assumeIsolated { self?.save() } }; pending = w; DispatchQueue.main.asyncAfter(deadline: .now() + 0.6, execute: w)
    }
    func saveNow() { save() }
    func save() {
        pending?.cancel(); pending = nil
        let d = theme.encoded(); guard d != disk else { return }
        do {
            if let now = try? Data(contentsOf: url), now != disk { throw DocumentError.changedOnDisk(url) }
            if !saved { try FileManager.default.createDirectory(at: backups, withIntermediateDirectories: true); try disk.write(to: backups.appendingPathComponent("Theme \(name.replacingOccurrences(of: "/", with: "-")) \(Int(Date().timeIntervalSince1970))"), options: .atomic); saved = true }
            try d.write(to: url, options: .atomic); disk = d; error = nil
        } catch { self.error = error.localizedDescription }
    }
    func replace(_ id: String, with s: ProSlide, _ action: String) {
        // Objects of a theme are marked as such, so applying another theme later replaces them.
        var s = s; var l = s.elements; for i in l.indices { let want = (l[i].raw.int(4) ?? 0) | 1; if l[i].raw.int(4) != want { l[i].raw.set(4, int: want) } }; if l != s.elements { s.elements = l }
        edit(action) { t in if let i = t.slides.firstIndex(where: { $0.id == id }) { t.slides[i].slide = s } }
    }
    func insert(_ s: ProSlide?, after id: String?, _ action: String) -> String? {
        let at = id.flatMap { id in theme.slides.firstIndex { $0.id == id } }
        var n = ProTheme.Slide(raw: WireMessage()); n.slide = s?.withNewIdentity() ?? ProSlide(size: theme.slides.first?.slide.size ?? ProSize(1920, 1080)); n.name = at.map { theme.slides[$0].name + " copy" } ?? "Slide"
        edit(action) { $0.slides.insert(n, at: at.map { $0 + 1 } ?? $0.slides.count) }; return n.id
    }
    func remove(_ ids: [String]) { edit("Delete slide") { $0.slides.removeAll { ids.contains($0.id) } } }
    func rename(_ id: String, _ name: String) { edit("Rename slide") { t in if let i = t.slides.firstIndex(where: { $0.id == id }) { t.slides[i].name = name } } }
    func move(_ id: String, _ d: Int) { edit("Move slide") { t in if let i = t.slides.firstIndex(where: { $0.id == id }), t.slides.indices.contains(i + d) { t.slides.swapAt(i, i + d) } } }
}
