import Core
import Foundation
import ProFormat
import Render

/// Makes slides of verses: from the texts that are open on the Bible page, with its options and its look.
@MainActor final class VerseSlides {
    /// Everything that decides how slides turn out. Slides made with another key are out of date.
    struct Key: Equatable { var bible: String, second: String?, options: ScriptureOptions, theme: ProSlide?, size: ProSize?, room: ScriptureLook.Room? }
    /// A chapter opened as a presentation.
    struct Deck { var key: Key, book: String, chapter: Int, together: ClosedRange<Int>?, document: PresentationDocument, slides: [ScriptureSlide], places: [ChapterSlides.Place], ids: [String]
        /// The slide a verse begins on, or the last one it takes.
        func slide(of verse: Int, atEnd: Bool = false) -> Int? { atEnd ? places.lastIndex { $0.verses.contains(verse) } : places.firstIndex { $0.verses.contains(verse) } }
        func place(_ i: Int) -> BiblePlace { BiblePlace(book: book, chapter: chapter, verses: places[i].verses) }
    }
    private unowned let bible: BibleModel // both live as long as the app
    private var decks: [Deck] = []
    init(_ b: BibleModel) { bible = b }
    private var model: InterchangeModel { bible.model }
    private var look: BibleLook { bible.look }

    // MARK: How
    var key: Key { Key(bible: bible.first?.info.fingerprint ?? "", second: bible.second?.info.fingerprint, options: options, theme: look.isOwn ? nil : model.ws.themeSlide(bible.options.theme), size: look.used?.size, room: ScriptureLook.room(look.used)) }
    /// With a look of its own the reference always has a box.
    private var options: ScriptureOptions { var o = bible.options; o.look = nil; o.usesLook = nil; if look.used != nil, o.reference != .none { o.reference = .box }; return o }
    /// With letters that must not get smaller, long verses take as many slides as they need. A box too low for a single line helps nobody, so then nothing is divided.
    private var excess: Scripture.Excess? {
        guard let l = look.used, let e = Theming.excess(in: l, across: bible.options.sideBySide), e(["A"]) <= 1 else { return nil }
        return e
    }
    private var builder: DeckBuilder { var b = DeckBuilder(theme: model.ws.themeSlide(bible.options.theme), groups: model.ws.groupColors.items); b.look = look.used; return b }
    /// The screens put the look on by themselves, so a chapter is ready sooner without it, and a change of the look leaves it as it is.
    private var airBuilder: DeckBuilder { guard let l = look.used else { return builder }; var b = DeckBuilder(groups: model.ws.groupColors.items); b.size = l.size; return b }

    // MARK: For the screen
    /// The chapter as a presentation. Verses divided in the same way use the same one, so going through a chapter writes nothing.
    func deck(_ p: BiblePlace) throws -> Deck {
        let k = key, joined = together(p)
        if let i = decks.firstIndex(where: { d in d.key == k && d.book == p.book && d.chapter == p.chapter && d.together == joined && d.places.contains { $0.part == 1 && $0.verses.lowerBound == p.verses.lowerBound } }) { let d = decks.remove(at: i); decks.insert(d, at: 0); return d }
        guard let b = bible.first?.bible, let name = b.book(p.book)?.name else { throw CocoaError(.fileNoSuchFile) }
        let c = Scripture.chapter(p.chapter, of: p.book, chosen: joined ?? p.verses.lowerBound...p.verses.lowerBound, in: b, with: bible.second?.bible, options: k.options, excess: excess), title = "\(name) \(p.chapter)"
        let made = Scripture.presentation(title, [(title, c.slides)], options: k.options, builder: airBuilder, from: (Passage(book: p.book, ranges: [.chapter(p.chapter)]), b))
        let d = Deck(key: k, book: p.book, chapter: p.chapter, together: joined, document: try PassageFiles.open(made, context: model.context), slides: c.slides, places: c.places, ids: made.cues.map(\.id))
        decks = Array(([d] + decks).prefix(6)); return d
    }
    /// Verses asked for together fill a slide of their own. Otherwise slides take as many as the options say.
    private func together(_ p: BiblePlace) -> ClosedRange<Int>? { let n = verses(p).count; return n < 2 || n == bible.options.versesPerSlide ? nil : p.verses }
    private func verses(_ p: BiblePlace) -> [Bible.Verse] { bible.first?.bible.chapter(of: p).filter { p.verses.contains($0.number) } ?? [] }
    /// What is on the screen, on the slides as they are made now.
    func again(_ a: BibleModel.Air) -> (deck: Deck, slide: Int)? {
        guard let d = try? deck(a.spot), let i = d.places.firstIndex(where: { $0.verses == a.spot.verses && $0.part == a.part }) ?? d.slide(of: a.spot.verses.lowerBound) else { return nil }
        return (d, i)
    }

    // MARK: For everything else
    /// The first slide of these verses as it will look, and how many they take.
    func sample(_ p: BiblePlace) -> (slide: ProSlide, parts: Int)? {
        guard let b = bible.first?.bible else { return nil }
        let o = joining(p), all = slides(p, b, o); var d = builder; d.fits = true
        guard let s = all.first, let slide = Scripture.cue(s, o, d).slide else { return nil }
        return (look.used != nil ? slide : Theming.fit(model.ws.themeSlide(model.lookTheme), to: slide), all.count)
    }
    /// Verses as a presentation of their own, to prepare a sermon.
    func presentation(_ p: BiblePlace) -> ProPresentation? {
        bible.first.map { let t = $0.bible.title(p); return Scripture.presentation(t, [(t, slides(p, $0.bible, options))], options: options, builder: builder, from: (p.passage, $0.bible)) }
    }
    /// Slides in the look of verses for any presentation, and words for other programs. `isOne`: all verses together, as on the screen.
    func clip(_ places: [BiblePlace], isOne: Bool) -> (slides: SlideClip, words: String)? {
        guard let b = bible.first?.bible else { return nil }
        var cues: [ProCue] = [], words: [String] = [], d = builder; d.fits = true
        for p in places {
            let o = isOne ? joining(p) : options
            for s in slides(p, b, o) { var c = Scripture.cue(s, o, d); c.isScripture = true; if !s.title.isEmpty { c.label = ProLabel(s.title) }; cues.append(c) }
            words.append(verses(p).map(\.text).joined(separator: " ") + "\n" + b.title(p))
        }
        return SlideClip(cues, name: places.count == 1 ? b.title(places[0]) : "Bible").map { ($0, words.joined(separator: "\n\n")) }
    }
    private func slides(_ p: BiblePlace, _ b: Bible, _ o: ScriptureOptions) -> [ScriptureSlide] { Scripture.slides(p.passage, in: b, with: bible.second?.bible, options: o, excess: excess) }
    /// The options with all verses of a place on one slide.
    private func joining(_ p: BiblePlace) -> ScriptureOptions { var o = options; o.versesPerSlide = max(o.versesPerSlide, verses(p).count); return o }
}
