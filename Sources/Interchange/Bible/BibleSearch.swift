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
    /// Lower case, no accents, single spaces around every word.
    static func fold(_ s: String) -> String {
        var out = " ", gap = true
        for u in s.lowercased().replacingOccurrences(of: "և", with: "եւ").folding(options: .diacriticInsensitive, locale: nil).unicodeScalars {
            if u.properties.isAlphabetic || (48...57).contains(u.value) { out.unicodeScalars.append(u); gap = false } else if u == "'" || u == "’" || u == "\u{AD}" || u == "՛" || u == "՜" || u == "՞" { continue } else if !gap { out += " "; gap = true }
        }
        return gap ? out : out + " "
    }
    static func terms(_ query: String) -> [String] {
        var out: [String] = []
        for (i, part) in query.components(separatedBy: CharacterSet(charactersIn: "\"“”„«»")).enumerated() {
            let f = fold(part).trimmingCharacters(in: .whitespaces)
            guard !f.isEmpty else { continue }
            if i % 2 == 1 { out.append(" \(f) ") } else { out += f.split(separator: " ").map { " \($0)" } }
        }
        return out
    }
    public func search(_ query: String, limit: Int = 300, isCancelled: () -> Bool = { false }) -> (hits: [Hit], total: Int) {
        let terms = Self.terms(query).map { Array($0.utf8) }.sorted { $0.count > $1.count }
        guard let first = terms.first, first.count > 2 else { return ([], 0) }
        var hits: [Hit] = [], total = 0
        bytes.withUnsafeBufferPointer { all in
            guard let base = all.baseAddress else { return }
            var at = 0, p = 0
            while at < all.count, let m = memmem(base + at, all.count - at, first, first.count) {
                if isCancelled() { return }
                let offset = UnsafePointer(m.assumingMemoryBound(to: UInt8.self)) - base
                var high = places.count - 1 // the last verse that starts at or before the match
                while p < high { let mid = (p + high + 1) / 2; if places[mid].start <= offset { p = mid } else { high = mid - 1 } }
                let start = places[p].start, end = p + 1 < places.count ? places[p + 1].start : all.count
                if terms.dropFirst().allSatisfy({ memmem(base + start, end - start, $0, $0.count) != nil }) {
                    total += 1
                    if hits.count < limit { let x = places[p], b = bible.books[x.book], v = b.chapters[x.chapter][x.verse]; hits.append(Hit(book: b.code, address: VerseAddress(x.chapter + 1, v.number), text: v.text)) }
                }
                at = end
            }
        }
        return (hits, total)
    }
}
