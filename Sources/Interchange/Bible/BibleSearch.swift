import Foundation
import os

/// Finds verses by words. All words must be in the verse, from their beginning; words in quotes must stand together.
public final class BibleSearch: Sendable {
    public struct Hit: Equatable, Sendable, Identifiable { public var book: String, address: VerseAddress, text: String; public var id: String { "\(book).\(address.chapter).\(address.verse)" } }
    private struct Place: Sendable { var book: Int, chapter: Int, verse: Int, start: Int }
    private let bible: Bible, bytes: [UInt8], places: [Place], hasArmenian: Bool, words = OSAllocatedUnfairLock<BibleWords?>(initialState: nil)

    public init(_ b: Bible) {
        bible = b
        var bytes: [UInt8] = [], places: [Place] = []
        for (i, book) in b.books.enumerated() { for (c, verses) in book.chapters.enumerated() { for (v, x) in verses.enumerated() {
            places.append(Place(book: i, chapter: c, verse: v, start: bytes.count))
            bytes.append(contentsOf: Self.fold(x.text).utf8); bytes.append(10)
        } } }
        self.bytes = bytes; self.places = places
        hasArmenian = b.books.contains { $0.chapters.contains { $0.contains { LyricParser.script($0.text) == .armenian } } }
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
        var out = text.components(separatedBy: " ").map { w in let f = fold(w); return (word: w, found: terms.contains { f.contains($0) }) }
        let latin = latin(query)
        if !latin.isEmpty, LyricParser.script(text) == .armenian {
            let words = out.map { fold($0.word).split(separator: " ") }
            for t in latin {
                for rare in [false, true] {
                    let hits = words.indices.filter { i in words[i].contains { ArmenianLatin.fit(t, $0, rare: rare) >= .begins } }
                    for i in hits { out[i].found = true }
                    if !hits.isEmpty { break }
                }
            }
        }
        return out
    }
    /// The words of a query that are written in Latin letters.
    static func latin(_ query: String) -> [[UInt8]] { query.components(separatedBy: splits).filter { LyricParser.script($0) == .latin }.compactMap(ArmenianLatin.typed) }
    static let splits = CharacterSet.whitespacesAndNewlines.union(CharacterSet(charactersIn: "\"“”„«».,;:!?()-–—"))
    /// The words of an Armenian text, for a query in Latin letters. Made when the first one comes.
    private func index() -> BibleWords { words.withLock { w in if let w { return w }; let n = BibleWords(bytes, places.map(\.start)); w = n; return n } }
    public func search(_ query: String, in book: String? = nil, limit: Int = 300, isCancelled: () -> Bool = { false }) -> (hits: [Hit], total: Int) {
        if hasArmenian, !Self.latin(query).isEmpty {
            let only = book.map { c in bible.books.firstIndex { $0.code == c } ?? -1 }, found = index().verses(query).filter { only == nil || places[$0].book == only }
            return (found.prefix(limit).map(hit), found.count)
        }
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
                if hits.count < limit { hits.append(hit(p)) }
            }
        }
        return (hits, total)
    }
    private func hit(_ p: Int) -> Hit { let x = places[p], b = bible.books[x.book], v = b.chapters[x.chapter][x.verse]; return Hit(book: b.code, address: VerseAddress(x.chapter + 1, v.number), text: v.text) }
}

/// Every word of a text once, and which of them stand where.
struct BibleWords: Sendable {
    private var spelled: [String] = [], letters: [UInt16] = [], starts: [Int] = [0], text: [Int32] = [], verses: [Int] = []
    init(_ bytes: [UInt8], _ places: [Int]) {
        var known: [ArraySlice<UInt8>: Int32] = [:]
        text.reserveCapacity(bytes.count / 8)
        for (p, a) in places.enumerated() {
            verses.append(text.count)
            for w in bytes[a..<(p + 1 < places.count ? places[p + 1] : bytes.count)].split(whereSeparator: { $0 == 32 || $0 == 10 }) {
                if let k = known[w] { text.append(k); continue }
                let n = Int32(spelled.count), s = String(decoding: w, as: UTF8.self)
                known[w] = n; text.append(n); spelled.append(s); letters += ArmenianLatin.letters(armenian: s); starts.append(letters.count)
            }
        }
        verses.append(text.count)
    }
    /// The verses in which everything that was asked for stands. Quoted words have to follow each other.
    func verses(_ query: String) -> [Int] {
        var terms: [[[Bool]]] = []
        for (i, part) in query.components(separatedBy: CharacterSet(charactersIn: "\"“”„«»")).enumerated() {
            let words = part.components(separatedBy: BibleSearch.splits).filter { $0.contains { $0.isLetter || $0.isNumber } }.map { known($0, whole: i % 2 == 1) }
            if i % 2 == 1 { if !words.isEmpty { terms.append(words) } } else { terms += words.map { [$0] } }
        }
        guard !terms.isEmpty else { return [] }
        return (0..<verses.count - 1).filter { v in
            let r = verses[v]..<verses[v + 1]
            return terms.allSatisfy { t in r.count >= t.count && (r.lowerBound...(r.upperBound - t.count)).contains { at in t.indices.allSatisfy { t[$0][Int(text[at + $0])] } } }
        }
    }
    /// Which words of the text are meant by a typed one.
    private func known(_ s: String, whole: Bool) -> [Bool] {
        guard LyricParser.script(s) == .latin, let t = ArmenianLatin.typed(s) else {
            let f = whole ? [BibleSearch.fold(s).trimmingCharacters(in: .whitespaces)] : BibleSearch.terms(s).joined().map { $0.trimmingCharacters(in: .whitespaces) }
            return spelled.map { w in f.contains { whole ? w == $0 : w.hasPrefix($0) } }
        }
        let plain = String(decoding: t, as: UTF8.self)
        for rare in [false, true] {
            let found = letters.withUnsafeBufferPointer { l in spelled.indices.map { i in
                ArmenianLatin.fit(t, UnsafeBufferPointer(rebasing: l[starts[i]..<starts[i + 1]]), rare: rare) >= (whole ? .whole : .begins) || (whole ? spelled[i] == plain : spelled[i].hasPrefix(plain))
            } }
            if found.contains(true) { return found }
        }
        return Array(repeating: false, count: spelled.count)
    }
}
