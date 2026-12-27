import Foundation
import CryptoKit
import Core

/// Gives presentations short identifiers for the network. Clients never send or see file paths, so they cannot ask for other files.
@MainActor final class Catalog {
    let context: AppContext
    private var known: [String: URL] = [:]
    init(_ c: AppContext) { context = c }

    nonisolated static func id(_ url: URL) -> String { Data(SHA256.hash(data: Data(url.standardizedFileURL.path.utf8)).prefix(12)).base64URL }
    /// Files that really are inside the library: a link pointing out of it does not count.
    func presentations(in library: Library) -> [URL] {
        let root = library.url.resolvingSymlinksInPath().path + "/"
        let list = context.workspace.presentations(in: library).filter { $0.resolvingSymlinksInPath().path.hasPrefix(root) }
        for u in list { known[Self.id(u)] = u }
        return list
    }
    func library(_ id: String) -> Library? { context.workspace.libraries.first { Self.id($0.url) == id } }
    /// Whether a path is a presentation directly inside a library, with no link leading out of it.
    private func isInside(_ u: URL) -> Bool {
        let file = u.standardizedFileURL
        guard file.pathExtension.lowercased() == "pro", FileManager.default.fileExists(atPath: file.path) else { return false }
        return context.workspace.libraries.contains { $0.url.standardizedFileURL.path == file.deletingLastPathComponent().path && file.resolvingSymlinksInPath().path.hasPrefix($0.url.resolvingSymlinksInPath().path + "/") }
    }
    func url(_ id: String) -> URL? {
        if let u = known[id], isInside(u) { return u }
        known[id] = nil
        for l in context.workspace.libraries { if let u = presentations(in: l).first(where: { Self.id($0) == id }) { return u } }
        return nil
    }
    func document(_ id: String) throws -> PresentationDocument {
        guard let u = url(id) else { throw ActionError(status: 404, message: "There is no such presentation") }
        do { return try context.documents.document(u) } catch { throw ActionError(status: 409, message: "This presentation cannot be opened") }
    }
    /// Identifier of a presentation named by path in a playlist or on air; nil when it is outside the libraries.
    func id(path: String) -> String? {
        let u = path.hasPrefix("/") ? URL(fileURLWithPath: path) : context.workspace.librariesURL.appendingPathComponent(path)
        guard isInside(u) else { return nil }
        let i = Self.id(u); known[i] = u
        return i
    }
}
