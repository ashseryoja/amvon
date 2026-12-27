import Foundation

/// Finds verses by words. All words must be in the verse, from their beginning; words in quotes must stand together.
public final class BibleSearch: Sendable {
    public struct Hit: Equatable, Sendable, Identifiable { public var book: String, address: VerseAddress, text: String; public var id: String { "\(book).\(address.chapter).\(address.verse)" } }
    private struct Place: Sendable { var book: Int, chapter: Int, verse: Int, start: Int }
    private let bible: Bible, bytes: [UInt8], places: [Place]

    public init(_ b: Bible) {
        bible = b
        var bytes: [UInt8] = [], places: [Place] = []
        for (i, book) in b.books.enumerated() { for (c, verses) in book.chapters.enumerated() { for (v, x) in verses.enumerated() {
            places.append(Place(book: i, chapter: c, verse: v, start: bytes.count))
            bytes.append(contentsOf: Self.fold(x.text).utf8); bytes.append(10)
        } } }
        self.bytes = bytes; self.places = places
    }
    /// Lower case, no accents, one spelling for Armenian, single spaces around every word.
    static func fold(_ s: String) -> String {
        var out = " ", word: [Unicode.Scalar] = [], armenian = false
        func close() { if !word.isEmpty { out.unicodeScalars.append(contentsOf: armenian ? ArmenianSpelling.fold(word) : word); out += " "; word.removeAll(keepingCapacity: true); armenian = false } }
        for u in s.lowercased().folding(options: .diacriticInsensitive, locale: nil).unicodeScalars {
            if ArmenianSpelling.isArmenian(u) { word.append(u); armenian = true }
            else if u.properties.isAlphabetic || (48...57).contains(u.value) { word.append(u) }
            else if ["'", "’", "\u{AD}", "՛", "՜", "՞", "՚"].contains(u) { continue } else { close() }
        }
        close()
        return out
    }
    /// What to look for: every word may be written in several ways, one of them has to be there.
    static func terms(_ query: String) -> [[String]] {
        var out: [[String]] = []
        for (i, part) in query.components(separatedBy: CharacterSet(charactersIn: "\"“”„«»")).enumerated() {
            if i % 2 == 1 { let f = fold(part).trimmingCharacters(in: .whitespaces); if !f.isEmpty { out.append([" \(f) "]) }; continue }
            // Armenian words are looked for from their beginning, which may be spelled differently once the word goes on.
            for w in part.components(separatedBy: .whitespacesAndNewlines) {
                let f = fold(w).split(separator: " ").map(String.init)
                let letters = w.lowercased().unicodeScalars.filter(ArmenianSpelling.isArmenian)
                if f.count == 1, !letters.isEmpty, !w.unicodeScalars.contains(where: { ("0"..."9").contains($0) || LyricParser.script(String($0)) == .latin }) { out.append(ArmenianSpelling.beginnings(String(String.UnicodeScalarView(letters))).map { " \($0)" }) } else { out += f.map { [" \($0)"] } }
            }
        }
        return out
    }
    /// The words of a verse, marked where they are what was looked for.
    static func marks(_ text: String, _ query: String) -> [(word: String, found: Bool)] {
        let terms = terms(query).joined().flatMap { $0.split(separator: " ").map { " \($0)" } }
        return text.components(separatedBy: " ").map { w in let f = fold(w); return (w, terms.contains { f.contains($0) }) }
    }
    public func search(_ query: String, in book: String? = nil, limit: Int = 300, isCancelled: () -> Bool = { false }) -> (hits: [Hit], total: Int) {
        let terms = Self.terms(query).map { $0.map { Array($0.utf8) } }.sorted { $0[0].count > $1[0].count }
        guard let first = terms.first, first[0].count > 2 else { return ([], 0) }
        let only = book.map { c in bible.books.firstIndex { $0.code == c } ?? -1 }
        var hits: [Hit] = [], total = 0
        bytes.withUnsafeBufferPointer { all in
            guard let base = all.baseAddress else { return }
            func found(_ t: [[UInt8]], _ from: Int, _ to: Int) -> Bool { t.contains { memmem(base + from, to - from, $0, $0.count) != nil } }
            for (p, x) in places.enumerated() {
                if p & 1023 == 0, isCancelled() { return }
                if let only, x.book != only { continue }
                let end = p + 1 < places.count ? places[p + 1].start : all.count
                guard terms.allSatisfy({ found($0, x.start, end) }) else { continue }
                total += 1
                if hits.count < limit { let b = bible.books[x.book], v = b.chapters[x.chapter][x.verse]; hits.append(Hit(book: b.code, address: VerseAddress(x.chapter + 1, v.number), text: v.text)) }
            }
        }
        return (hits, total)
    }
}
