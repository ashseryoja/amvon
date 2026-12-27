import Foundation
import Core
import ProFormat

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
    public init() {}
}

/// Verses put onto slides, before any styling.
public struct ScriptureSlide: Equatable, Sendable, Identifiable {
    public var id = UUID()
    public var title: String, texts: [String], references: [String]
    public init(title: String, texts: [String], references: [String]) { self.title = title; self.texts = texts; self.references = references }
    public static func == (a: Self, b: Self) -> Bool { a.title == b.title && a.texts == b.texts && a.references == b.references }
}

public enum Scripture {
    public static func slides(_ p: Passage, in first: Bible, with second: Bible?, options o: ScriptureOptions) -> [ScriptureSlide] {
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
            let longest = boxes.map(\.count).max() ?? 0, n = o.longest > 0 ? max(1, Int((Double(longest) / Double(o.longest)).rounded(.up))) : 1
            let cut = boxes.map { divide($0, n) }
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

    /// A presentation with one group per passage.
    public static func presentation(_ name: String, _ parts: [(title: String, slides: [ScriptureSlide])], options o: ScriptureOptions, builder b: DeckBuilder) -> ProPresentation {
        b.presentation(name, sections: parts.map { p in (p.title, p.slides.map { cue($0, o, b) }) })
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
            boxes.append(.init("Reference", names.joined(separator: " · "), frame: ProRect(w * 0.0625, h * 0.87, w * 0.875, line), fontSize: 48 * h / 1080))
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
    public let info: BibleInfo, bible: Bible, search: BibleSearch
    init(_ i: BibleInfo, _ b: Bible) { info = i; bible = b; search = BibleSearch(b) }
    var names: [(name: String, code: String)] { bible.books.map { ($0.name, $0.code) } }
}
