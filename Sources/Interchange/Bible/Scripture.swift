import Foundation
import Core
import ProFormat
import Render

/// How verses become slides.
public struct ScriptureOptions: Codable, Equatable, Sendable {
    public enum Reference: String, Codable, CaseIterable, Sendable {
        case after, before, box, none
        public var title: String { switch self { case .after: "After the text"; case .before: "Before the text"; case .box: "In its own box"; case .none: "Off" } }
    }
    public var versesPerSlide = 1, numbers = false, newLines = false, reference = Reference.after, addsTranslation = false
    /// Verses longer than this many letters are divided over several slides. 0 never divides.
    public var longest = 260
    public var firstBox = "Original", secondBox = "Armenian", sideBySide = false
    public var theme: ThemeReference?
    /// A look of their own for verses, a slide with the boxes “Verse” and “Reference”, and whether it is used. Optional, so older settings stay readable.
    public var look: Data?, usesLook: Bool?
    public init() {}
}

/// Verses put onto slides, before any styling.
public struct ScriptureSlide: Equatable, Sendable, Identifiable {
    public var id = UUID()
    public var title: String, texts: [String], references: [String]
    public init(title: String, texts: [String], references: [String]) { self.title = title; self.texts = texts; self.references = references }
    public static func == (a: Self, b: Self) -> Bool { a.title == b.title && a.texts == b.texts && a.references == b.references }
}

/// The slides of a chapter and the verses on each of them.
public struct ChapterSlides: Equatable, Sendable {
    /// A long verse takes several slides: `part` of `parts`.
    public struct Place: Equatable, Sendable { public var verses: ClosedRange<Int>, part: Int, parts: Int }
    public var slides: [ScriptureSlide] = [], places: [Place] = []
}

public enum Scripture {
    /// How many times too high texts are for their place; up to 1 they fit.
    public typealias Excess = ([String]) -> Double
    /// `excess`: for letters that must not get smaller. What does not fit then goes on the next slide, so no words are lost.
    public static func slides(_ p: Passage, in first: Bible, with second: Bible?, options o: ScriptureOptions, excess: Excess? = nil) -> [ScriptureSlide] {
        let found = first.verses(p)
        var out: [ScriptureSlide] = [], i = 0
        while i < found.count {
            // A slide never jumps over verses that were not asked for.
            var j = i + 1
            while j < found.count, j - i < max(1, o.versesPerSlide), follows(found[j - 1], found[j], first.book(p.book)) { j += 1 }
            let part = Array(found[i..<j]), other = second.map { twin(part, p.book, first, $0) }
            i = j
            var boxes = [join(part, o)], titles = [title(part, p.book, first, o)]
            if let second, let other { boxes.append(join(other, o)); titles.append(other.isEmpty ? "" : title(other, p.book, second, o)) }
            let longest = boxes.map(\.count).max() ?? 0; var n = o.longest > 0 ? max(1, Int((Double(longest) / Double(o.longest)).rounded(.up))) : 1
            var cut = boxes.map { divide($0, n) }
            if let excess {
                func worst() -> Double { (0..<(cut.map(\.count).max() ?? 0)).map { k in excess(cut.map { $0.indices.contains(k) ? $0[k] : "" }) }.max() ?? 0 }
                var w = worst(), tries = 0
                while w > 1, n < 30, tries < 8 { n = min(30, max(n + 1, Int((Double(n) * w * 0.9).rounded(.up)))); cut = boxes.map { divide($0, n) }; w = worst(); tries += 1 }
            }
            for k in 0..<(cut.map(\.count).max() ?? 0) { out.append(ScriptureSlide(title: title(part, p.book, first, nil), texts: cut.map { $0.indices.contains(k) ? $0[k] : "" }, references: titles)) }
        }
        return out
    }
    private static func follows(_ a: Bible.Found, _ b: Bible.Found, _ book: Bible.Book?) -> Bool {
        if a.address.chapter == b.address.chapter { return b.address.verse == (a.verse.end ?? a.verse.number) + 1 }
        return b.address.chapter == a.address.chapter + 1 && book?.chapter(a.address.chapter).last?.number == a.address.verse
    }
    /// The same verses in the other translation.
    private static func twin(_ v: [Bible.Found], _ book: String, _ a: Bible, _ b: Bible) -> [Bible.Found] {
        guard let from = b.book(book) else { return [] }
        var out: [Bible.Found] = []
        for x in v { for n in x.verse.number...(x.verse.end ?? x.verse.number) {
            let t = book == "PSA" ? PsalmNumbers.map(VerseAddress(x.address.chapter, n), from: a, to: b) : VerseAddress(x.address.chapter, n)
            if let w = from.chapter(t.chapter).first(where: { $0.number <= t.verse && ($0.end ?? $0.number) >= t.verse }) { let f = Bible.Found(VerseAddress(t.chapter, w.number), w); if !out.contains(f) { out.append(f) } }
        } }
        return out
    }
    private static func join(_ v: [Bible.Found], _ o: ScriptureOptions) -> String { v.map { (o.numbers ? "\($0.verse.label) " : "") + $0.verse.text }.joined(separator: o.newLines ? "\n" : " ") }
    private static func title(_ v: [Bible.Found], _ book: String, _ b: Bible, _ o: ScriptureOptions?) -> String {
        guard let first = v.first, let last = v.last else { return "" }
        return b.title(Passage(book: book, ranges: [.init(first.address, VerseAddress(last.address.chapter, last.verse.end ?? last.verse.number))])) + (o?.addsTranslation == true && !b.short.isEmpty ? " (\(b.short))" : "")
    }
    /// Divides a text into parts of about the same length, at the end of a sentence or clause if there is one nearby.
    static func divide(_ s: String, _ n: Int) -> [String] {
        guard n > 1 else { return [s] }
        var out: [String] = [], rest = Substring(s)
        for left in stride(from: n, to: 1, by: -1) {
            let target = rest.count / left, reach = max(12, target / 2)
            guard target > 0 else { break }
            var best: (Int, Substring.Index)?, i = rest.startIndex, at = 0, previous: Character = " "
            while i < rest.endIndex, at <= target + reach {
                if rest[i] == " " || rest[i] == "\n", at >= target - reach, at > 0 {
                    let rank = ".!?։:".contains(previous) ? 0 : ";,—–՝»”".contains(previous) ? target / 5 : target / 2
                    let score = abs(at - target) + rank
                    if best == nil || score < best!.0 { best = (score, i) }
                }
                previous = rest[i]; i = rest.index(after: i); at += 1
            }
            guard let cut = best?.1 else { break }
            out.append(String(rest[..<cut]).trimmingCharacters(in: .whitespaces)); rest = rest[rest.index(after: cut)...]
        }
        out.append(String(rest).trimmingCharacters(in: .whitespaces))
        return out
    }

    /// A whole chapter as slides, so that the screen can go on from any verse, by the keyboard as well as by a remote.
    /// `chosen`: several verses asked for together stay together. One verse begins a slide of its own.
    public static func chapter(_ n: Int, of book: String, chosen: ClosedRange<Int>, in first: Bible, with second: Bible?, options o: ScriptureOptions, excess: Excess? = nil) -> ChapterSlides {
        let all = first.book(book)?.chapter(n) ?? [], per = max(1, o.versesPerSlide)
        guard !all.isEmpty else { return ChapterSlides() }
        let a = all.firstIndex { ($0.end ?? $0.number) >= chosen.lowerBound } ?? 0, z = max(a, all.lastIndex { $0.number <= chosen.upperBound } ?? a)
        func pieces(_ r: Range<Int>) -> [Range<Int>] { stride(from: r.lowerBound, to: r.upperBound, by: per).map { $0..<min($0 + per, r.upperBound) } }
        var out = ChapterSlides()
        for r in pieces(0..<a) + (z > a ? [a..<(z + 1)] + pieces((z + 1)..<all.count) : pieces(a..<all.count)) {
            let from = all[r.lowerBound].number, to = all[r.upperBound - 1].end ?? all[r.upperBound - 1].number; var x = o; x.versesPerSlide = r.count
            let made = slides(Passage(book: book, ranges: [.init(.init(n, from), .init(n, to))]), in: first, with: second, options: x, excess: excess)
            for (i, s) in made.enumerated() { out.slides.append(s); out.places.append(.init(verses: from...max(from, to), part: i + 1, parts: made.count)) }
        }
        return out
    }
    /// A presentation with one group per passage.
    /// `from`: the passage and its Bible. Named in the file, which marks the words as Scripture here and in ProPresenter.
    public static func presentation(_ name: String, _ parts: [(title: String, slides: [ScriptureSlide])], options o: ScriptureOptions, builder: DeckBuilder, from: (Passage, Bible)? = nil) -> ProPresentation {
        var b = builder; b.fits = true
        var p = b.presentation(name, sections: parts.map { p in (p.title, p.slides.map { cue($0, o, b) }) })
        if let (passage, bible) = from, let r = passage.ranges.first {
            func range(_ a: Int, _ z: Int) -> WireMessage { var m = WireMessage(); m.set(1, int: a); m.set(2, int: z); return m }
            let last = bible.book(passage.book)?.chapter(r.to.chapter).last.map { $0.end ?? $0.number } ?? 1
            var m = WireMessage(); m.set(2, string: bible.book(passage.book)?.name ?? passage.book); m.set(3, message: range(r.from.chapter, r.to.chapter)); m.set(4, message: range(max(1, r.from.verse), min(last, r.to.verse)))
            m.set(5, string: bible.name); if !bible.short.isEmpty { m.set(6, string: bible.short) }
            p.raw.set(15, message: m)
        }
        return p
    }
    static func cue(_ s: ScriptureSlide, _ o: ScriptureOptions, _ b: DeckBuilder) -> ProCue {
        var texts = s.texts
        for i in texts.indices where s.references.indices.contains(i) && !s.references[i].isEmpty && !texts[i].isEmpty {
            switch o.reference { case .after: texts[i] += "\n\(s.references[i])"; case .before: texts[i] = "\(s.references[i])\n\(texts[i])"; default: break }
        }
        var boxes = b.boxes(zip([o.firstBox, o.secondBox], texts).map { ($0, $1) })
        let w = b.size.width, h = b.size.height
        if boxes.count == 2, o.sideBySide {
            for i in 0..<2 { boxes[i].frame = ProRect(w * (0.05 + 0.46 * Double(i)), h * 0.083, w * 0.44, h * 0.834) }
        }
        if o.reference == .box {
            let line = h * 0.09
            for i in boxes.indices { boxes[i].frame.y = boxes[i].frame.y * 0.93; boxes[i].frame.height *= 0.9 }
            let names = s.references.filter { !$0.isEmpty }.reduce(into: [String]()) { if !$0.contains($1) { $0.append($1) } }
            boxes.append(.init(Theming.reference, names.joined(separator: " · "), frame: ProRect(w * 0.0625, h * 0.87, w * 0.875, line), fontSize: 48 * h / 1080))
        }
        return b.cue(boxes, name: s.title)
    }
}
extension Bible { var short: String { abbreviation.isEmpty ? (name.count <= 12 ? name : "") : abbreviation } }

// MARK: Storage
public struct BibleInfo: Codable, Equatable, Identifiable, Sendable {
    public var id = UUID()
    public var name: String, abbreviation: String, language: String, books: Int, verses: Int, source: String, fingerprint: String
    public var added = Date()
    /// Address of the website the text came from, and when it was last compared with it.
    public var site: String?, checked: Date?
}
/// A translation in memory with its search index.
public final class LoadedBible: Sendable {
    public let info: BibleInfo, bible: Bible, search: BibleSearch, finder: BookFinder
    init(_ i: BibleInfo, _ b: Bible) { info = i; bible = b; search = BibleSearch(b); finder = BookFinder(b) }
    var names: [(name: String, code: String)] { bible.books.map { ($0.name, $0.code) } }
}
