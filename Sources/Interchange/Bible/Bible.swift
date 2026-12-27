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
    /// How many verses each psalm has in one tradition of numbering.
    struct Count: Sendable {
        var verses: [Int], isGreek: Bool
        init(_ b: Bible) { verses = b.book("PSA")?.chapters.map { $0.last.map { $0.end ?? $0.number } ?? 0 } ?? []; isGreek = b.usesGreekPsalms }
        private init(_ v: [Int], greek: Bool) { verses = v; isGreek = greek }
        subscript(c: Int) -> Int { verses.indices.contains(c - 1) ? verses[c - 1] : 0 }
        /// English Bibles, and those that number the same way.
        static let english = Count([6, 12, 8, 8, 12, 10, 17, 9, 20, 18, 7, 8, 6, 7, 5, 11, 15, 50, 14, 9, 13, 31, 6, 10, 22, 12, 14, 9, 11, 12, 24, 11, 22, 22, 28, 12, 40, 22, 13, 17, 13, 11, 5, 26, 17, 11, 9, 14, 20, 23, 19, 9, 6, 7, 23, 13, 11, 11, 17, 12, 8, 12, 11, 10, 13, 20, 7, 35, 36, 5, 24, 20, 28, 23, 10,
            12, 20, 72, 13, 19, 16, 8, 18, 12, 13, 17, 7, 18, 52, 17, 16, 15, 5, 23, 11, 13, 12, 9, 9, 5, 8, 28, 22, 35, 45, 48, 43, 13, 31, 7, 10, 10, 9, 8, 18, 19, 2, 29, 176, 7, 8, 9, 4, 8, 5, 6, 5, 6, 8, 8, 3, 18, 3, 3, 21, 26, 9, 8, 24, 13, 10, 7, 12, 15, 21, 10, 20, 14, 9, 6], greek: false)
        /// The Russian Synodal Bible: Greek numbers, and titles counted as verses.
        static let russian = Count([6, 12, 9, 9, 13, 11, 18, 10, 39, 7, 9, 6, 7, 5, 11, 15, 51, 15, 10, 14, 32, 6, 10, 22, 12, 14, 9, 11, 13, 25, 11, 22, 23, 28, 13, 40, 23, 14, 18, 14, 12, 5, 27, 18, 12, 10, 15, 21, 23, 21, 11, 7, 9, 24, 14, 12, 12, 18, 14, 9, 13, 12, 11, 14, 20, 8, 36, 37, 6, 24, 20, 28, 23, 11, 13,
            21, 72, 13, 20, 17, 8, 19, 13, 14, 17, 7, 19, 53, 17, 16, 16, 5, 23, 11, 13, 12, 9, 9, 5, 8, 29, 22, 35, 45, 48, 43, 14, 31, 7, 10, 10, 9, 26, 9, 10, 2, 29, 176, 7, 8, 9, 4, 8, 5, 6, 5, 6, 8, 8, 3, 18, 3, 3, 21, 26, 9, 8, 24, 14, 10, 8, 12, 15, 21, 10, 11, 9, 14, 9, 6], greek: true)
    }
    /// A psalm typed by its Russian name is meant as Russian Bibles number it, by its English or Armenian name as those do, whatever translation is open.
    /// Nil if this translation numbers psalms the same way, or its own name was typed.
    static func typed(_ p: Passage, name: String, in b: Bible) -> Passage? {
        let s = LyricParser.script(name)
        guard p.book == "PSA", s != .other, s != LyricParser.script(b.book("PSA")?.name ?? "") else { return nil }
        let from = s == .cyrillic ? Count.russian : .english, to = Count(b)
        guard from.isGreek != to.isGreek else { return nil }
        let r = p.ranges.map { r -> Passage.Range in
            guard (1...150).contains(r.from.chapter), (r.from.chapter...150).contains(r.to.chapter) else { return r }
            var a = map(VerseAddress(r.from.chapter, max(1, r.from.verse)), from: from, to: to), z = max(a, map(VerseAddress(r.to.chapter, min(r.to.verse, from[r.to.chapter])), from: from, to: to))
            // A whole psalm stays whole, unless its neighbour is part of the same psalm here.
            let c = r.from.chapter, d = r.to.chapter
            if r.from.verse <= 0, c == 1 || map(VerseAddress(c - 1, from[c - 1]), from: from, to: to).chapter != a.chapter { a.verse = 0 }
            if r.to.verse == .max, d == 150 || map(VerseAddress(d + 1, 1), from: from, to: to).chapter != z.chapter { z.verse = .max }
            return .init(a, z)
        }
        return r == p.ranges ? nil : Passage(book: p.book, ranges: r)
    }
    /// Address in `to` of a psalm verse of `from`.
    public static func map(_ a: VerseAddress, from: Bible, to: Bible) -> VerseAddress { map(a, from: Count(from), to: Count(to)) }
    static func map(_ a: VerseAddress, from: Count, to: Count) -> VerseAddress {
        func count(_ b: Count, _ c: Int) -> Int { b[c] }
        let g = from.isGreek, h = to.isGreek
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
