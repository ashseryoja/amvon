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
    public init(_ ws: Workspace) {
        folder = ws.root.appendingPathComponent("Bibles"); list = Store(ws.root.appendingPathComponent("Settings/bibles.json"))
        watch = list.objectWillChange.sink { [weak self] in self?.objectWillChange.send() }
    }
    private func file(_ id: UUID) -> URL { folder.appendingPathComponent("\(id.uuidString).json") }

    public func add(_ url: URL) async throws -> (info: BibleInfo, isNew: Bool) {
        let folder = folder
        let r = try await Task.detached(priority: .userInitiated) { () throws -> (BibleInfo, Bible, Data) in
            let b = try BibleFile.read(url, isCancelled: { Task.isCancelled })
            let e = JSONEncoder(); e.outputFormatting = [.sortedKeys, .withoutEscapingSlashes]
            let d = try e.encode(b)
            return (BibleInfo(name: b.name.isEmpty ? url.deletingPathExtension().lastPathComponent : b.name, abbreviation: b.abbreviation, language: b.language, books: b.books.count, verses: b.verseCount, source: url.lastPathComponent, fingerprint: SHA256.hash(data: d).map { String(format: "%02x", $0) }.joined()), b, d)
        }.value
        if let old = list.items.first(where: { $0.fingerprint == r.0.fingerprint }) { return (old, false) }
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        try r.2.write(to: file(r.0.id), options: .atomic)
        list.items.append(r.0); list.save()
        return (r.0, true)
    }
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
        try? FileManager.default.trashItem(at: file(id), resultingItemURL: nil)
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
