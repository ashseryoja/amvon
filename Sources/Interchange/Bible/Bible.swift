import Foundation

/// One translation. Loaded from a file the user provides; Amvon comes without any.
public struct Bible: Codable, Equatable, Sendable {
    public struct Verse: Codable, Equatable, Sendable {
        public var number: Int, text: String
        /// The last number when several verses are translated together.
        public var end: Int?
        public init(_ number: Int, _ text: String, end: Int? = nil) { self.number = number; self.text = text; self.end = end }
        enum CodingKeys: String, CodingKey { case number = "n", text = "t", end = "e" }
        public var label: String { end.map { "\(number)–\($0)" } ?? "\(number)" }
    }
    public struct Book: Codable, Equatable, Sendable, Identifiable {
        public var code: String, name: String, chapters: [[Verse]]
        public init(code: String, name: String, chapters: [[Verse]]) { self.code = code; self.name = name; self.chapters = chapters }
        public var id: String { code }
        /// Verses of a chapter, counted from 1.
        public func chapter(_ n: Int) -> [Verse] { chapters.indices.contains(n - 1) ? chapters[n - 1] : [] }
    }
    public var name: String, abbreviation: String, language: String, books: [Book]
    public init(name: String, abbreviation: String = "", language: String = "", books: [Book] = []) { self.name = name; self.abbreviation = abbreviation; self.language = language; self.books = books }
    public func book(_ code: String) -> Book? { books.first { $0.code == code } }
    public var verseCount: Int { books.reduce(0) { $0 + $1.chapters.reduce(0) { $0 + $1.count } } }

    /// The Greek and Slavonic tradition joins psalms 9 and 10, so most numbers after them are one lower.
    public var usesGreekPsalms: Bool { (book("PSA")?.chapter(9).last.map { $0.end ?? $0.number } ?? 0) > 30 }
}

public struct VerseAddress: Hashable, Codable, Sendable, Comparable {
    public var chapter: Int, verse: Int
    public init(_ chapter: Int, _ verse: Int) { self.chapter = chapter; self.verse = verse }
    public static func < (a: Self, b: Self) -> Bool { (a.chapter, a.verse) < (b.chapter, b.verse) }
}

/// Part of a book: “13:4–7,13”.
public struct Passage: Hashable, Sendable {
    /// `verse` 0 at the start and `Int.max` at the end mean the whole chapter.
    public struct Range: Hashable, Sendable { public var from: VerseAddress, to: VerseAddress
        public init(_ from: VerseAddress, _ to: VerseAddress) { self.from = from; self.to = to }
        public static func chapter(_ n: Int) -> Range { .init(.init(n, 0), .init(n, .max)) }
        var isWhole: Bool { from.verse <= 0 && to.verse == .max }
    }
    public var book: String, ranges: [Range]
    public init(book: String, ranges: [Range]) { self.book = book; self.ranges = ranges }

    /// “13:4–7, 13”
    public var numbers: String {
        var out = "", chapter = 0
        for r in ranges {
            if !out.isEmpty { out += r.from.chapter == chapter && !r.isWhole ? ", " : "; " }
            if r.isWhole { out += r.from.chapter == r.to.chapter ? "\(r.from.chapter)" : "\(r.from.chapter)–\(r.to.chapter)"; chapter = r.to.chapter; continue }
            if r.from.chapter != chapter { out += "\(r.from.chapter):" }
            out += "\(max(r.from.verse, 1))"
            if r.to.chapter != r.from.chapter { out += r.to.verse == .max ? "–\(r.to.chapter)" : "–\(r.to.chapter):\(r.to.verse)" } else if r.to.verse == .max { out += "–" } else if r.to.verse != r.from.verse { out += "–\(r.to.verse)" }
            chapter = r.to.chapter
        }
        return out
    }
}

public extension Bible {
    struct Found: Equatable, Sendable { public var address: VerseAddress, verse: Verse; public init(_ a: VerseAddress, _ v: Verse) { address = a; verse = v } }
    /// Verses of a passage, in order, each once.
    func verses(_ p: Passage) -> [Found] {
        guard let b = book(p.book) else { return [] }
        var out: [Found] = [], seen: Set<VerseAddress> = []
        for r in p.ranges {
            guard r.from.chapter >= 1, r.from.chapter <= r.to.chapter else { continue }
            for c in r.from.chapter...min(r.to.chapter, max(b.chapters.count, r.from.chapter)) {
                for v in b.chapter(c) where VerseAddress(c, v.end ?? v.number) >= r.from && VerseAddress(c, v.number) <= r.to { let a = VerseAddress(c, v.number); if seen.insert(a).inserted { out.append(Found(a, v)) } }
            }
        }
        return out
    }
    /// The name to print for a passage, in this translation's own words.
    func title(_ p: Passage) -> String { "\(book(p.book)?.name ?? BibleBook.code(p.book)?.name(language: language) ?? p.book) \(p.numbers)" }
}

/// Finds the same verses in a translation that numbers the psalms differently.
public enum PsalmNumbers {
    static func count(_ b: Bible, _ c: Int) -> Int { b.book("PSA")?.chapter(c).last.map { $0.end ?? $0.number } ?? 0 }
    /// Address in `to` of a psalm verse of `from`.
    public static func map(_ a: VerseAddress, from: Bible, to: Bible) -> VerseAddress {
        let g = from.usesGreekPsalms, h = to.usesGreekPsalms
        /// Numbered titles shift the verses by one or two.
        func shifted(_ c: Int, by base: Int = 0, limit: ClosedRange<Int> = -2...2, _ length: Int? = nil) -> VerseAddress {
            let d = (length ?? count(to, c)) - count(from, a.chapter)
            return VerseAddress(c, max(1, a.verse + (length == nil && limit.contains(d) ? d : 0) + base))
        }
        if g == h { return shifted(a.chapter) }
        let c = a.chapter, v = a.verse
        if !g { // Hebrew numbers → Greek numbers
            switch c {
            case 1...8, 148...150: return shifted(c)
            case 9: return VerseAddress(9, v + max(0, count(to, 9) - count(from, 10) - count(from, 9)))
            case 10: return VerseAddress(9, v + count(to, 9) - count(from, 10))
            case 114: return VerseAddress(113, v)
            case 115: return VerseAddress(113, v + count(to, 113) - count(from, 115))
            case 116: return v <= 9 ? VerseAddress(114, v) : VerseAddress(115, v - 9)
            case 147: return v <= 11 ? VerseAddress(146, v) : VerseAddress(147, v - 11)
            default: return shifted(c - 1)
            }
        }
        switch c { // Greek numbers → Hebrew numbers
        case 1...8, 148...150: return shifted(c)
        case 9:
            let start = count(from, 9) - count(to, 10)
            return v > start ? VerseAddress(10, v - start) : VerseAddress(9, max(1, v - max(0, start - count(to, 9))))
        case 113:
            let start = count(from, 113) - count(to, 115)
            return v > start ? VerseAddress(115, v - start) : VerseAddress(114, v)
        case 114: return VerseAddress(116, v)
        case 115: return VerseAddress(116, v + 9)
        case 146: return VerseAddress(147, v)
        case 147: return VerseAddress(147, v + 11)
        default: return shifted(c + 1)
        }
    }
}
