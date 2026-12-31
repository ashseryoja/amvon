import Foundation
import Combine
import ProFormat

public enum DocumentError: LocalizedError {
    case changedOnDisk(URL), verificationFailed(URL)
    public var errorDescription: String? {
        switch self {
        case .changedOnDisk(let u): "“\(u.deletingPathExtension().lastPathComponent)” was changed by another program. Reload it or save a copy."
        case .verificationFailed(let u): "“\(u.lastPathComponent)” could not be verified after saving. The previous version was kept."
        }
    }
}

/// An open presentation with undo and autosave.
@MainActor public final class PresentationDocument: ObservableObject, Identifiable {
    public let url: URL
    @Published public private(set) var content: ProPresentation
    @Published public private(set) var lastError: Error?
    public let undo = UndoManager()
    private let backups: URL
    private var diskData: Data
    private var hasBackup = false
    private var pending: DispatchWorkItem?
    public nonisolated var id: URL { url }

    public init(url: URL, backups: URL) throws {
        self.url = url; self.backups = backups
        diskData = try Data(contentsOf: url)
        content = try ProPresentation(data: diskData)
    }
    /// Arrangement to follow instead of the one saved in the file, for example the one a playlist item asks for. An empty string means group order.
    @Published public var arrangement: String?
    /// Slides in the running order in use. `live.slide.index` and `CommandCenter.show(position:)` count in this list.
    public func sequence() -> [(group: ProGroup, cue: ProCue)] { content.sequence(arrangement: arrangement) }
    /// True while an edit waits to be saved or could not be saved.
    public var hasUnsavedChanges: Bool { pending != nil || lastError != nil }
    /// Takes over a change made by another program. With unsaved edits it does nothing: saving then reports the conflict.
    public func pickUpOutsideChange() throws {
        guard !hasUnsavedChanges, let now = try? Data(contentsOf: url), now != diskData else { return }
        try reloadFromDisk()
    }
    fileprivate func discard() { pending?.cancel(); pending = nil }
    /// The only way to change a document: records undo and schedules a save.
    public func edit(_ name: String, _ change: (inout ProPresentation) -> Void) {
        var next = content
        change(&next)
        guard next != content else { return }
        apply(next, name)
    }
    private func apply(_ next: ProPresentation, _ name: String) {
        let old = content
        undo.registerUndo(withTarget: self) { d in MainActor.assumeIsolated { d.apply(old, name) } }
        undo.setActionName(name)
        content = next
        pending?.cancel()
        let work = DispatchWorkItem { [weak self] in MainActor.assumeIsolated { self?.saveNow() } }
        pending = work
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.8, execute: work)
    }
    public func saveNow() { do { try save(); lastError = nil } catch { lastError = error } }
    public func save() throws {
        pending?.cancel(); pending = nil
        let data = content.encoded()
        guard data != diskData else { return }
        guard try ProPresentation(data: data) == content else { throw DocumentError.verificationFailed(url) }
        if let now = try? Data(contentsOf: url), now != diskData { throw DocumentError.changedOnDisk(url) }
        if !hasBackup {
            try FileManager.default.createDirectory(at: backups, withIntermediateDirectories: true)
            let stamp = ISO8601DateFormatter().string(from: Date()).replacingOccurrences(of: ":", with: "-")
            try diskData.write(to: backups.appendingPathComponent("\(url.deletingPathExtension().lastPathComponent) \(stamp).pro"), options: .atomic)
            hasBackup = true
        }
        try data.write(to: url, options: .atomic)
        diskData = data
    }
    public func reloadFromDisk() throws {
        let data = try Data(contentsOf: url)
        pending?.cancel(); pending = nil
        content = try ProPresentation(data: data); diskData = data; undo.removeAllActions(); lastError = nil
    }
}

@MainActor public final class DocumentStore: ObservableObject {
    private var open: [URL: PresentationDocument] = [:]
    private let backups: URL
    private var failures: [URL: AnyCancellable] = [:]
    /// Told once when the changes of a presentation cannot be saved, whichever part of the app made them.
    public var onFailure: ((PresentationDocument, String) -> Void)?
    @Published public var current: PresentationDocument?
    /// Identifiers of the slides (cues) selected in show mode. The quick style popover works on these, or on the whole presentation when empty.
    @Published public var selectedCues: Set<String> = []
    public init(backups: URL) { self.backups = backups }
    public func document(_ url: URL) throws -> PresentationDocument {
        let key = url.standardizedFileURL
        if let d = open[key] { return d }
        let d = try PresentationDocument(url: key, backups: backups)
        open[key] = d
        failures[key] = d.$lastError.removeDuplicates { ($0 == nil) == ($1 == nil) }.sink { [weak self, weak d] e in if let e, let d { self?.onFailure?(d, e.localizedDescription) } }
        return d
    }
    public func create(named name: String, in library: Library) throws -> PresentationDocument {
        let safe = name.replacingOccurrences(of: "/", with: "-").replacingOccurrences(of: ":", with: "-")
        var url = library.url.appendingPathComponent(safe + ".pro"), n = 2
        while FileManager.default.fileExists(atPath: url.path) { url = library.url.appendingPathComponent("\(safe) \(n).pro"); n += 1 }
        try ProPresentation(name: url.deletingPathExtension().lastPathComponent).encoded().write(to: url, options: .withoutOverwriting)
        return try document(url)
    }
    /// Forgets a presentation whose file was moved or deleted. Unsaved edits are dropped, so save first if they matter.
    public func close(_ url: URL) {
        guard let d = open.removeValue(forKey: url.standardizedFileURL) else { return }
        failures[d.url] = nil
        d.discard()
        if current === d { current = nil }
    }
    /// The presentation if it is open already, without opening it.
    public func opened(_ url: URL) -> PresentationDocument? { open[url.standardizedFileURL] }
    /// Answers with the presentations that could not be saved.
    @discardableResult public func saveAll() -> [PresentationDocument] { open.values.filter { $0.saveNow(); return $0.lastError != nil } }
}
