import Foundation

/// What is typed into a search field. Case, accents and punctuation do not matter, neither does ё, and the words may come in any order.
public struct SearchText: Equatable, Sendable {
    public let words: [String]
    public init(_ typed: String) { words = Self.fold(typed).split(separator: " ").map(String.init) }
    /// Nothing to look for: everything fits.
    public var isEmpty: Bool { words.isEmpty }
    public func matches(_ s: String) -> Bool { isEmpty || matches(folded: Self.fold(s)) }
    /// The same for a text that went through `fold` before, for long lists.
    public func matches(folded s: String) -> Bool { words.allSatisfy { s.contains($0) } }
    /// Letters and digits in lower case without accents, words parted by one space.
    public static func fold(_ s: String) -> String {
        var out = "", gap = false
        for u in s.folding(options: [.caseInsensitive, .diacriticInsensitive, .widthInsensitive], locale: nil).unicodeScalars {
            if CharacterSet.alphanumerics.contains(u) { if gap, !out.isEmpty { out.append(" ") }; gap = false; out.unicodeScalars.append(u) }
            else if u != "'" && u != "’" && u != "ʼ" { gap = true }
        }
        return out
    }
}
public extension String {
    /// True when every word of a search is in this text.
    func matches(_ query: String) -> Bool { SearchText(query).matches(self) }
}

public extension AppContext {
    /// Where a presentation is now: its own place, or the library that holds a file of the same name since it was moved.
    func locate(presentation path: String) -> URL? {
        let url = URL(fileURLWithPath: path), there = { (u: URL) in FileManager.default.fileExists(atPath: u.path) }
        return there(url) ? url : workspace.libraries.lazy.map { $0.url.appendingPathComponent(url.lastPathComponent) }.first(where: there)
    }
    /// Where a picture, video or sound is now: its own place, the media folder of the workspace, or the file the media bin was pointed at.
    func locate(media path: String) -> URL? {
        let url = URL(fileURLWithPath: path); if let u = resolve(url) { return u }
let name = (path as NSString).lastPathComponent
        return workspace.media.items.lazy.flatMap(\.items).first { ($0.path as NSString).lastPathComponent == name && FileManager.default.fileExists(atPath: $0.path) }.map { URL(fileURLWithPath: $0.path) }
    }
    /// The file of a playlist entry. Nil for headings and placeholders, and when the file is nowhere to be found.
    func locate(_ i: PlaylistItem) -> URL? {
        switch i.content { case .presentation(let path, _): locate(presentation: path); case .media(let path): locate(media: path); case .header, .placeholder: nil }
    }
}
