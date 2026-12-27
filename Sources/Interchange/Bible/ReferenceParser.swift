import Foundation

/// Understands references as people write them: “John 3:16-18”, “Ин. 3:16–18”, “1 Кор 13:4-7,13; 14:1”, “Псалом 22”, “Jude 3”.
public enum ReferenceParser {
    public struct Result: Equatable, Sendable {
        public var passages: [Passage] = []
        /// The names of the books as they were typed, one for each passage.
        public var names: [String] = []
        /// Books a beginning could mean, to offer them while typing.
        public var suggestions: [String] = []
    }
    static let single: Set<String> = ["OBA", "PHM", "2JN", "3JN", "JUD", "LJE", "MAN", "PS2", "SUS", "BEL"]
    private static let shape = try! NSRegularExpression(pattern: "^\\s*((?:[1-4]|I{1,3}(?=[\\s.]))?\\s*(?:[-‑]?\\s*(?:е|я|ая|ое|st|nd|rd|րդ|ին)(?=[\\s.]))?\\s*[.]?\\s*\\p{L}[\\p{L}\\p{M}\\s.'’()-]*?)[\\s.,]*(\\d[\\d\\s:.,;–—−‑-]*)?$", options: [.caseInsensitive])

    /// `names` are the book names of the open translation, which may be in any language.
    public static func parse(_ text: String, names: [(name: String, code: String)] = []) -> Result {
        var out = Result(), book: String?, name = ""
        for part in text.components(separatedBy: ";") {
            let p = part.trimmingCharacters(in: .whitespacesAndNewlines)
            guard !p.isEmpty else { continue }
            let all = NSRange(p.startIndex..., in: p)
            if let m = shape.firstMatch(in: p, range: all), let r = Range(m.range(at: 1), in: p) {
                let (code, candidates) = BibleBook.find(String(p[r]), names: names)
                guard let code else { out.suggestions = candidates; return out }
                book = code; name = String(p[r]).trimmingCharacters(in: .whitespaces)
                guard let q = Range(m.range(at: 2), in: p) else { out.passages.append(Passage(book: code, ranges: [])); out.names.append(name); out.suggestions = candidates; continue }
                guard let ranges = numbers(String(p[q]), single: single.contains(code)) else { return out }
                out.passages.append(Passage(book: code, ranges: ranges)); out.names.append(name)
            } else if let book, let ranges = numbers(p, single: single.contains(book)) {
                if out.passages.last?.book == book { out.passages[out.passages.count - 1].ranges += ranges } else { out.passages.append(Passage(book: book, ranges: ranges)); out.names.append(name) }
            } else { return out }
        }
        return out
    }
    /// “13:4-7,13” · “3:16-4:2” · “3-4” · “22”. Nil if it makes no sense.
    static func numbers(_ s: String, single: Bool) -> [Passage.Range]? {
        var t = s.replacingOccurrences(of: "[–—−‑]", with: "-", options: .regularExpression)
        t = t.replacingOccurrences(of: "\\s*([:.,-])\\s*", with: "$1", options: .regularExpression).trimmingCharacters(in: CharacterSet(charactersIn: " .,:"))
        t = t.replacingOccurrences(of: "(\\d)\\.(\\d)", with: "$1:$2", options: .regularExpression)
        if !t.contains(":") {
            // “3 16” and “3, 16” are a chapter and a verse.
            t = t.replacingOccurrences(of: "^(\\d+)\\s+(\\d+)", with: "$1:$2", options: .regularExpression)
            if !t.contains(":"), !single { t = t.replacingOccurrences(of: "^(\\d+),(\\d+)", with: "$1:$2", options: .regularExpression) }
        }
        t = t.replacingOccurrences(of: " ", with: ",")
        var out: [Passage.Range] = [], chapter: Int? = single && !t.contains(":") ? 1 : nil
        for piece in t.components(separatedBy: ",") where !piece.isEmpty {
            let ends = piece.components(separatedBy: "-")
            guard ends.count <= 2 else { return nil }
            func read(_ x: String) -> (Int?, Int)? {
                let n = x.components(separatedBy: ":").map { Int($0) }
                guard n.count <= 2, n.allSatisfy({ $0.map { (0...999).contains($0) } ?? false }) else { return nil }
                return n.count == 2 ? (n[0], n[1]!) : (nil, n[0]!)
            }
            guard let a = read(ends[0]) else { return nil }
            let open = ends.count == 2 && ends[1].isEmpty // “3:16-” up to the end of the chapter
            let b = ends.count == 2 && !open ? read(ends[1]) : nil
            if ends.count == 2, !open, b == nil { return nil }
            if let c = a.0 { chapter = c } else if chapter == nil { // chapters only
                guard a.1 >= 1 else { return nil }
                if let b, let c = b.0 { out.append(.init(.init(a.1, 0), .init(c, b.1))); chapter = c; continue }
                let last = b?.1 ?? a.1; guard last >= a.1 else { return nil }
                out.append(.init(.init(a.1, 0), .init(last, .max))); continue
            }
            let from = VerseAddress(chapter!, a.1), to: VerseAddress = open ? .init(chapter!, .max) : b.map { VerseAddress($0.0 ?? chapter!, $0.1) } ?? from
            guard from.chapter >= 1, to >= from else { return nil }
            out.append(.init(from, to)); chapter = to.chapter
        }
        return out.isEmpty ? nil : out
    }
}
