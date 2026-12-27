import Combine
import CryptoKit
import Foundation
import Core
import ProFormat

/// The translations the user has added, kept inside the workspace.
@MainActor public final class BibleShelf: ObservableObject {
    public let list: Store<BibleInfo>
    private let folder: URL
    private var loaded: [UUID: LoadedBible] = [:]
    private var watch: AnyCancellable?
    /// Puts a file into the Trash. Tests replace it, so that nothing of theirs ends up there.
    var discard: (URL) -> Void = { try? FileManager.default.trashItem(at: $0, resultingItemURL: nil) }
    public init(_ ws: Workspace) {
        folder = ws.root.appendingPathComponent("Bibles"); list = Store(ws.root.appendingPathComponent("Settings/bibles.json"))
        watch = list.objectWillChange.sink { [weak self] in self?.objectWillChange.send() }
    }
    private func file(_ id: UUID) -> URL { folder.appendingPathComponent("\(id.uuidString).json") }

    private nonisolated static func pack(_ b: Bible) throws -> (data: Data, fingerprint: String) {
        let e = JSONEncoder(); e.outputFormatting = [.sortedKeys, .withoutEscapingSlashes]
        let d = try e.encode(b)
        return (d, SHA256.hash(data: d).map { String(format: "%02x", $0) }.joined())
    }
    public func add(_ url: URL) async throws -> (info: BibleInfo, isNew: Bool) {
        let b = try await offMain { try BibleFile.read(url, isCancelled: { Task.isCancelled }) }
        return try await add(b, source: url.lastPathComponent, name: url.deletingPathExtension().lastPathComponent)
    }
    /// `site`: the address the text came from.
    public func add(_ b: Bible, source: String, name: String = "", site: String? = nil) async throws -> (info: BibleInfo, isNew: Bool) {
        let p = try await offMain { try Self.pack(b) }
        if let old = list.items.first(where: { $0.fingerprint == p.fingerprint && $0.site == site }) { return (old, false) }
        let i = BibleInfo(name: b.name.isEmpty ? name.isEmpty ? source : name : b.name, abbreviation: b.abbreviation, language: b.language, books: b.books.count, verses: b.verseCount, source: source, fingerprint: p.fingerprint, site: site, checked: site == nil ? nil : Date())
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        try p.data.write(to: file(i.id), options: .atomic)
        list.items.append(i); list.save()
        return (i, true)
    }
    /// Puts a newer text in the place of a translation. The old text goes to the Trash.
    public func replace(_ id: UUID, with b: Bible) async throws {
        let p = try await offMain { try Self.pack(b) }
        guard let k = list.items.firstIndex(where: { $0.id == id }) else { throw CocoaError(.fileNoSuchFile) }
        let fm = FileManager.default, u = file(id), old = "\(FileName.safe(list.items[k].name)) \(Date().formatted(.iso8601.dateSeparator(.dash).timeSeparator(.omitted))).json"
        let new = folder.appendingPathComponent("\(id.uuidString).new")
        try p.data.write(to: new, options: .atomic)
        do { _ = try fm.replaceItemAt(u, withItemAt: new, backupItemName: old, options: .withoutDeletingBackupItem) } catch { try? fm.removeItem(at: new); throw error }
        discard(folder.appendingPathComponent(old))
        var i = list.items[k]; i.books = b.books.count; i.verses = b.verseCount; i.fingerprint = p.fingerprint; i.checked = Date()
        list.items[k] = i; list.save(); loaded[id] = nil
    }
    func noteChecked(_ id: UUID) { if let k = list.items.firstIndex(where: { $0.id == id }) { list.items[k].checked = Date(); list.save() } }
    public func load(_ id: UUID) async throws -> LoadedBible {
        if let l = loaded[id] { return l }
        guard let info = list.items.first(where: { $0.id == id }) else { throw CocoaError(.fileNoSuchFile) }
        let u = file(id)
        let l = try await Task.detached(priority: .userInitiated) { LoadedBible(info, try JSONDecoder().decode(Bible.self, from: Data(contentsOf: u))) }.value
        loaded[id] = l
        return l
    }
    /// The file goes to the Trash, so a translation removed by mistake can be put back.
    public func remove(_ id: UUID) {
        list.items.removeAll { $0.id == id }; list.save(); loaded[id] = nil
        discard(file(id))
    }
}

/// Passages shown at once are written as small presentations, so next, previous, stage screens and remotes work as with any other.
@MainActor enum PassageFiles {
    static let keep = 40
    static func open(_ p: ProPresentation, context: AppContext) throws -> PresentationDocument {
        let folder = context.workspace.root.appendingPathComponent("Passages"), fm = FileManager.default
        try fm.createDirectory(at: folder, withIntermediateDirectories: true)
        let u = FileName.free(folder, FileName.safe(p.name), "pro")
        try p.encoded().write(to: u, options: .withoutOverwriting)
        // Old ones go, except those still on air.
        let used = Set([context.live.slide?.document, context.live.announcement?.document, context.documents.current?.url, u].compactMap { $0?.standardizedFileURL.path })
        let all = ((try? fm.contentsOfDirectory(at: folder, includingPropertiesForKeys: [.creationDateKey], options: .skipsHiddenFiles)) ?? []).filter { $0.pathExtension == "pro" }
            .map { ($0, (try? $0.resourceValues(forKeys: [.creationDateKey]))?.creationDate ?? .distantPast) }.sorted { $0.1 > $1.1 }
        for (old, _) in all.dropFirst(keep) where !used.contains(old.standardizedFileURL.path) { context.documents.close(old); try? fm.removeItem(at: old) }
        return try context.documents.document(u)
    }
}
