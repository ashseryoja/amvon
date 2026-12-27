import Foundation

/// What an import, export or restore did, in words for the user.
public struct Report: Equatable, Sendable {
    public struct Line: Equatable, Sendable, Identifiable {
        public enum Level: Int, Sendable { case done, note, skipped, failed }
        public let id = UUID()
        public var level: Level, text: String, detail: String
        public static func == (a: Self, b: Self) -> Bool { a.level == b.level && a.text == b.text && a.detail == b.detail }
    }
    public var title: String, lines: [Line] = [], cancelled = false
    /// Where the result is, for “Show in Finder”.
    public var location: URL?
    /// A new presentation to open.
    public var opens: URL?
    public init(_ title: String) { self.title = title }
    public mutating func add(_ level: Line.Level, _ text: String, _ detail: String = "") { lines.append(Line(level: level, text: text, detail: detail)) }
    public func count(_ l: Line.Level) -> Int { lines.filter { $0.level == l }.count }
    public var text: String {
        ([title] + lines.map { l in
            let mark = switch l.level { case .done: "Done"; case .note: "Note"; case .skipped: "Skipped"; case .failed: "Failed" }
            return "\(mark): \(l.text)" + (l.detail.isEmpty ? "" : ". \(l.detail)")
        }).joined(separator: "\n")
    }
}
/// What to do when something with the same name or identifier is already in the workspace.
public enum ConflictPolicy: String, Codable, CaseIterable, Sendable {
    case skip, replace, keepBoth
    public var title: String { switch self { case .skip: "Keep mine"; case .replace: "Replace mine"; case .keepBoth: "Keep both" } }
    public var help: String {
        switch self {
        case .skip: "Whatever is already in Amvon stays as it is; only new things are added."
        case .replace: "Things in Amvon are replaced. Presentations are copied to Backups first."
        case .keepBoth: "Changed things arrive as a second copy with a number in the name."
        }
    }
}
public struct Progress: Equatable, Sendable { public var text: String, done: Int, total: Int
    public init(_ text: String, _ done: Int = 0, _ total: Int = 0) { self.text = text; self.done = done; self.total = total } }
func plural(_ n: Int, _ one: String, _ many: String? = nil) -> String { "\(n.formatted()) \(n == 1 ? one : many ?? one + "s")" }

/// “3 copied, 12 already here”
func tally(_ parts: [(Int, String)]) -> String { let p = parts.filter { $0.0 > 0 }.map { "\($0.0.formatted()) \($0.1)" }; return p.isEmpty ? "nothing to copy" : p.joined(separator: ", ") }

/// Copies files without ever changing the original, and checks that the copy has the same bytes.
public enum SafeCopy {
    public enum Outcome: Equatable, Sendable { case copied(URL), identical(URL), replaced(URL), kept(URL) }
    public static func copy(_ source: URL, to folder: URL, name: String? = nil, policy: ConflictPolicy, backups: URL) throws -> Outcome {
        let fm = FileManager.default, target = folder.appendingPathComponent(name ?? source.lastPathComponent)
        try fm.createDirectory(at: folder, withIntermediateDirectories: true)
        if fm.fileExists(atPath: target.path) {
            if fm.contentsEqual(atPath: source.path, andPath: target.path) { return .identical(target) }
            switch policy {
            case .skip: return .kept(target)
            case .keepBoth:
                // A second run must not add a third copy.
                let stem = target.deletingPathExtension().lastPathComponent, ext = target.pathExtension
                var n = 2
                while true {
                    let u = folder.appendingPathComponent("\(stem) \(n)" + (ext.isEmpty ? "" : "." + ext))
                    if !fm.fileExists(atPath: u.path) { try place(source, u); return .copied(u) }
                    if fm.contentsEqual(atPath: source.path, andPath: u.path) { return .identical(u) }
                    n += 1
                }
            case .replace:
                try keep(target, in: backups)
                try place(source, target)
                return .replaced(target)
            }
        }
        try place(source, target)
        return .copied(target)
    }
    /// Puts a dated copy of a file into Backups.
    static func keep(_ u: URL, in backups: URL) throws {
        try FileManager.default.createDirectory(at: backups, withIntermediateDirectories: true)
        try FileManager.default.copyItem(at: u, to: FileName.free(backups, "\(u.deletingPathExtension().lastPathComponent) \(stamp())", u.pathExtension))
    }
    static func stamp(_ d: Date = Date()) -> String { let f = DateFormatter(); f.locale = Locale(identifier: "en_US_POSIX"); f.dateFormat = "yyyy-MM-dd HH-mm-ss"; return f.string(from: d) }
    private static func place(_ source: URL, _ target: URL) throws {
        let fm = FileManager.default, part = target.deletingLastPathComponent().appendingPathComponent(".amvon-\(UUID().uuidString).part")
        do {
            try fm.copyItem(at: source, to: part)
            guard fm.contentsEqual(atPath: source.path, andPath: part.path) else { throw CocoaError(.fileWriteUnknown) }
            if fm.fileExists(atPath: target.path) { _ = try fm.replaceItemAt(target, withItemAt: part) } else { try fm.moveItem(at: part, to: target) }
        } catch { try? fm.removeItem(at: part); throw error }
    }
}
