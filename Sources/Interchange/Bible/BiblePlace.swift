import Foundation

/// Some verses of one chapter.
struct BiblePlace: Equatable {
    var book = "", chapter = 1, verses = 1...1
    /// Whether all verses of another place are in this one.
    func holds(_ p: BiblePlace) -> Bool { isBeside(p) && verses.contains(p.verses.lowerBound) && verses.contains(p.verses.upperBound) }
    /// In the same chapter.
    func isBeside(_ p: BiblePlace) -> Bool { book == p.book && chapter == p.chapter }
    var passage: Passage { Passage(book: book, ranges: [.init(.init(chapter, verses.lowerBound), .init(chapter, verses.upperBound))]) }
    /// “16”, “16–18”
    var numbers: String { verses.count == 1 ? "\(verses.lowerBound)" : "\(verses.lowerBound)–\(verses.upperBound)" }
}

/// Places gathered one after the other.
extension [BiblePlace] {
    func has(_ p: BiblePlace) -> Bool { contains { $0.holds(p) } }
    /// Adds a place, or takes it out if it is there. Verses next to each other make one place; taking one out of the middle leaves two.
    func toggled(_ p: BiblePlace) -> [BiblePlace] {
        if has(p) {
            return flatMap { r -> [BiblePlace] in
                guard r.isBeside(p), r.verses.overlaps(p.verses) else { return [r] }
                var a = r, z = r, out: [BiblePlace] = []
                if r.verses.lowerBound < p.verses.lowerBound { a.verses = r.verses.lowerBound...p.verses.lowerBound - 1; out.append(a) }
                if r.verses.upperBound > p.verses.upperBound { z.verses = p.verses.upperBound + 1...r.verses.upperBound; out.append(z) }
                return out
            }
        }
        var new = p, out: [BiblePlace] = [], at: Int?
        for r in self {
            guard r.isBeside(p), r.verses.lowerBound <= p.verses.upperBound + 1, r.verses.upperBound >= p.verses.lowerBound - 1 else { out.append(r); continue }
            new.verses = Swift.min(new.verses.lowerBound, r.verses.lowerBound)...Swift.max(new.verses.upperBound, r.verses.upperBound); at = at ?? out.count
        }
        out.insert(new, at: at ?? out.count); return out
    }
}

extension Bible.Verse {
    /// The numbers it stands for: several when verses are translated together.
    var numbers: ClosedRange<Int> { number...max(number, end ?? number) }
}
extension Bible.Book {
    /// The next chapter with verses in this direction; a translation may lack some.
    func chapter(from n: Int, by d: Int) -> Int? {
        var n = n + d; while chapters.indices.contains(n - 1), chapter(n).isEmpty { n += d }
        return chapters.indices.contains(n - 1) ? n : nil
    }
}
extension Bible {
    /// All verses of the chapter a place is in.
    func chapter(of p: BiblePlace) -> [Verse] { book(p.book)?.chapter(p.chapter) ?? [] }
    /// The verse with this number, also when it is translated together with others.
    func verse(_ n: Int, of p: BiblePlace) -> Verse? { chapter(of: p).first { $0.numbers.contains(n) } }
    /// Verses that are translated together are chosen together.
    func whole(_ r: ClosedRange<Int>, of p: BiblePlace) -> ClosedRange<Int> {
        guard let a = verse(r.lowerBound, of: p) ?? chapter(of: p).first else { return r }
        let z = verse(r.upperBound, of: p) ?? chapter(of: p).last { $0.number <= r.upperBound } ?? a
        return a.number...max(a.number, z.numbers.upperBound)
    }
    func place(_ book: String, _ chapter: Int, _ r: ClosedRange<Int> = 1...1) -> BiblePlace { var p = BiblePlace(book: book, chapter: chapter); p.verses = whole(r, of: p); return p }
    /// The first chapter of a book that is there.
    func beginning(_ code: String) -> BiblePlace? { book(code)?.chapters.firstIndex { !$0.isEmpty }.map { place(code, $0 + 1) } }
    /// The verse after or before a place, over the end of a chapter too.
    func neighbour(_ p: BiblePlace, _ d: Int) -> BiblePlace? {
        let all = chapter(of: p)
        if let v = d > 0 ? all.first(where: { $0.number > p.verses.upperBound }) : all.last(where: { $0.numbers.upperBound < p.verses.lowerBound }) { return BiblePlace(book: p.book, chapter: p.chapter, verses: v.numbers) }
        guard let k = book(p.book), let n = k.chapter(from: p.chapter, by: d), let v = d > 0 ? k.chapter(n).first : k.chapter(n).last else { return nil }
        return BiblePlace(book: p.book, chapter: n, verses: v.numbers)
    }
    /// The verse of this chapter with the most, or the fewest, letters.
    func extreme(longest: Bool, of p: BiblePlace) -> BiblePlace {
        let all = chapter(of: p), v = longest ? all.max { $0.text.count < $1.text.count } : all.min { $0.text.count < $1.text.count }
        return v.map { BiblePlace(book: p.book, chapter: p.chapter, verses: $0.numbers) } ?? p
    }
    func title(_ p: BiblePlace) -> String { title(p.passage) }
}
