import AppKit
import Combine
import SwiftUI
import Core
import ProFormat
import Render

/// The Bible page: the texts that are open, the place chosen in them, and what of it is on the screen.
/// The fields, the search for words, the making of slides and the look are parts of their own.
@MainActor final class BibleModel: ObservableObject {
    static let mode = "bible"
    /// A place that people see now.
    struct Air: Equatable { var spot: BiblePlace, part: Int, parts: Int, index: Int }

    // MARK: State
    @Published private(set) var first: LoadedBible?
    @Published private(set) var second: LoadedBible?
    @Published private(set) var problem: String?
    @Published private(set) var isAdding = false
    /// What is chosen. The arrows and Return work with this.
    @Published private(set) var spot = BiblePlace() { didSet { if copied != nil { copied = nil }; if stays != spot { stays = nil } } }
    /// A place that was clicked in its list. It is in sight already, so the list must not move under the pointer.
    private(set) var stays: BiblePlace?
    /// The last verse that was chosen for itself, not only come to with its chapter. ⌘-click on another one gathers it too.
    private var named: BiblePlace?
    /// Places gathered to be copied together, in the order they were chosen. Nil: one place at a time, as usual.
    @Published private(set) var picks: [BiblePlace]?
    /// How many slides were just put on the pasteboard.
    @Published private(set) var copied: Int?
    @Published private(set) var air: Air?
    @Published var searchesBook = false { didSet { if searchesBook != oldValue { search() } } }
    @Published private(set) var saved: URL?
    /// The window with the look of verses is open over the page.
    @Published var editsLook = false

    let model: InterchangeModel, words = WordSearch() // all of them live as long as the app
    private(set) lazy var fields = BibleFields(self)
    private(set) lazy var slides = VerseSlides(self)
    private(set) lazy var site = SiteModel(self)
    private(set) lazy var look = BibleLook(self)
    private lazy var keys = BibleKeys(self)
    private var onAir: VerseSlides.Deck?, watch: AnyCancellable?, started = false
    private let live: Part<[String?]>

    init(_ m: InterchangeModel) {
        model = m
        live = Part(m.context.live) { l in [l.slide?.document?.standardizedFileURL.path, l.slide?.cueID] }
        _ = keys
        watch = live.$value.dropFirst().sink { [weak self] v in self?.follow(v[0], v[1]) }
    }
    var options: ScriptureOptions { get { model.options.scripture } set { model.options.scripture = newValue; objectWillChange.send() } }
    /// What is changed here is on the screen at once, whatever it is.
    func bind<T>(_ k: WritableKeyPath<ScriptureOptions, T>) -> Binding<T> { Binding { self.options[keyPath: k] } set: { self.options[keyPath: k] = $0; self.renew() } }
    /// The page is the one in the main window now.
    var isOpen: Bool { model.context.ui.mode == Self.mode }

    // MARK: Translations
    /// Reads the text once. The app does it soon after the start, so the page opens at once.
    func start() async {
        guard !started else { return }; started = true
        await use(first: model.options.bible ?? model.shelf.list.items.first?.id)
        if let r = model.options.recentPassages.first { open(r); named = nil }
        if !fields.typeEarly() { fields.refresh() }
        await use(second: model.options.secondBible)
        if let p = Launch.option("--pick") { gather(true); for x in p.split(separator: ";") { fields.type(String(x), in: .book); pick() } }
        if let l = Launch.option("--look") { look.use(l != "screen"); look.part = .init(rawValue: l) ?? .verse; editsLook = true }
        if let q = Launch.option("--query") { fields.type(q, in: .book); if fields.matches == [] { fields.find(q) } else if Launch.runs { show() } }
    }
    private func load(_ id: UUID?) async -> LoadedBible? {
        guard let id, model.shelf.list.items.contains(where: { $0.id == id }) else { return nil }
        do { let b = try await model.shelf.load(id); problem = nil; return b } catch { problem = error.localizedDescription; return nil }
    }
    func use(first id: UUID?) async {
        let b = await load(id); first = b
        if model.options.bible != b?.info.id { model.options.bible = b?.info.id }
        if let b, second?.info.id == b.info.id { second = nil; model.options.secondBible = nil }
        settleSpot()
    }
    func use(second id: UUID?) async { let b = id == first?.info.id ? nil : await load(id); second = b; if model.options.secondBible != b?.info.id { model.options.secondBible = b?.info.id } }
    /// A new translation is opened at once: next to the open one if it is in another language, otherwise in its place.
    func take(_ i: BibleInfo) async { started = true; if let f = first, second == nil, f.bible.language != i.language { await use(second: i.id) } else if second?.info.id != i.id { await use(first: i.id) } }
    /// The text of a translation was replaced. What is on air stays as it is.
    func reload(_ id: UUID) async { if first?.info.id == id { first = await load(id); settleSpot() }; if second?.info.id == id { second = await load(id) } }
    func add(_ urls: [URL]) async {
        guard !isAdding else { return }
        isAdding = true; started = true; defer { isAdding = false }
        for u in urls { do { let r = try await model.shelf.add(u); problem = nil; if first == nil { await use(first: r.info.id) } else if r.isNew, second == nil { await use(second: r.info.id) } } catch { problem = error.localizedDescription } }
    }
    func choose() async { await add(await model.choose("Choose a Bible: a ProPresenter module (bible.db3), USFM, OSIS, Zefania XML or SoftProjector. A folder with one file per book works too.", button: "Add", extensions: BibleFile.extensions, folders: true, many: true)) }
    func remove(_ i: BibleInfo) async { model.shelf.remove(i.id); if second?.info.id == i.id { await use(second: nil) }; if first?.info.id == i.id { await use(first: model.shelf.list.items.first?.id) } }
    /// Another translation may not have the chosen place.
    private func settleSpot() {
        search()
        if let b = first?.bible {
            if b.verse(spot.verses.lowerBound, of: spot) == nil { spot = b.books.lazy.compactMap { b.beginning($0.code) }.first ?? BiblePlace() } else { spot.verses = b.whole(spot.verses, of: spot) }
        } else { spot = BiblePlace() }
        fields.reset()
    }

    // MARK: Reading the text
    var book: Bible.Book? { first?.bible.book(spot.book) }
    var verses: [Bible.Verse] { first?.bible.chapter(of: spot) ?? [] }
    func title(_ p: BiblePlace) -> String { first?.bible.title(p) ?? "" }
    /// The shortest and the longest verse of the open chapter, to see what limits of the size do.
    func extreme(longest: Bool) -> BiblePlace { first?.bible.extreme(longest: longest, of: spot) ?? spot }

    // MARK: Choosing
    /// Typing has come to this place.
    func lead(to p: BiblePlace) { if spot != p { spot = p } }
    /// The same for a verse that is meant itself.
    func name(_ p: BiblePlace) { lead(to: p); named = p }
    private func choose(_ p: BiblePlace) { fields.forget(); name(p) }
    /// `keys`: the field for what comes next gets the keys.
    func choose(book code: String, keys: Bool = true) {
        guard let p = first?.bible.beginning(code) else { return }
        fields.forget(); spot = p; if keys { fields.focus(.chapter) }
    }
    func choose(chapter n: Int, keys: Bool = true) {
        guard let b = first?.bible, book?.chapter(n).isEmpty == false else { return }
        fields.forget(); spot = b.place(spot.book, n); if keys { fields.focus(.verse) }
    }
    func choose(verse n: Int, upTo: Bool = false) {
        guard let b = first?.bible else { return }
        let a = spot.verses
        choose(b.place(spot.book, spot.chapter, upTo ? min(n, a.lowerBound)...max(n, n < a.lowerBound ? a.upperBound : n) : n...n)); fields.focus(.verse)
    }
    /// The next or previous verse. The screen goes along when it shows the chosen one.
    func go(_ d: Int) { if picks == nil, air?.spot == spot { step(d) } else if let p = first?.bible.neighbour(spot, d) { choose(p); fields.refresh() } }
    /// Takes one more verse, or one less.
    func extend(_ d: Int) {
        let all = verses, r = spot.verses
        guard let i = all.lastIndex(where: { $0.number <= r.upperBound }), all.indices.contains(i + d), all[i + d].number >= r.lowerBound else { return }
        name(BiblePlace(book: spot.book, chapter: spot.chapter, verses: r.lowerBound...all[i + d].numbers.upperBound)); fields.refresh()
    }
    /// A reference from the list of earlier ones.
    @discardableResult func open(_ reference: String) -> Bool {
        guard let b = first, let p = ReferenceParser.parse(reference, names: b.names).passages.first, let r = p.ranges.first, b.bible.book(p.book)?.chapter(r.from.chapter).isEmpty == false else { return false }
        choose(b.bible.place(p.book, r.from.chapter, max(1, r.from.verse)...max(1, r.from.verse, r.to.chapter == r.from.chapter ? r.to.verse : .max)))
        fields.settle(except: fields.entry == .words ? .words : nil); return true
    }

    // MARK: Clicks
    func click(verse n: Int, _ m: NSEvent.ModifierFlags = []) { let before = chosen; choose(verse: n, upTo: m.contains(.shift)); stays = spot; pick(m, after: before) }
    func click(book code: String) { let isWhole = fields.matches == nil; choose(book: code); if isWhole { stays = spot } }
    func click(_ h: BibleSearch.Hit, _ m: NSEvent.ModifierFlags = []) { let before = chosen; choose(h); stays = spot; pick(m, after: before) }
    /// A place in the history.
    func click(_ reference: String, _ m: NSEvent.ModifierFlags = []) { let before = chosen; guard open(reference) else { return }; pick(m, after: before); if !fields.isSearching { fields.focus(.verse) } }
    /// Two clicks bring a verse to the screen, but not while places are gathered.
    var showsOnDoubleClick: Bool { picks == nil && !NSEvent.modifierFlags.contains(.command) }

    // MARK: Several places
    func gather(_ on: Bool) { guard on != (picks != nil) else { return }; picks = on ? [] : nil; copied = nil; if !on { named = nil } }
    /// The highlighted place, if somebody chose it.
    private var chosen: BiblePlace? { named == spot ? named : nil }
    /// A click with Command gathers without the button, and what was chosen before comes along. A plain click only gathers when that was asked for.
    private func pick(_ m: NSEvent.ModifierFlags, after before: BiblePlace?) {
        if picks == nil, m.contains(.command) { gather(true); if let before, before != spot { picks = [before] } }
        pick()
    }
    /// Adds the chosen place to the others, or takes it out again.
    func pick() { if let p = picks, !verses.isEmpty { left(p.toggled(spot)) } }
    func unpick(_ s: BiblePlace) { if let p = picks { left(p.filter { $0 != s }) } }
    /// Taking out the last place ends gathering.
    private func left(_ p: [BiblePlace]) { if p.isEmpty { gather(false) } else { picks = p } }
    var isPicked: Bool { picks?.has(spot) ?? false }
    /// The verses of the open chapter that are among the gathered places.
    var picked: [ClosedRange<Int>] { picks?.filter { $0.isBeside(spot) }.map(\.verses) ?? [] }
    /// Puts the gathered places, or the chosen one, on the pasteboard: as slides in the look of verses for any presentation, as words for other programs.
    func copy(to board: NSPasteboard = .general) {
        guard !verses.isEmpty else { return }
        let several = picks.flatMap { $0.isEmpty ? nil : $0 }
        guard let c = slides.clip(several ?? [spot], isOne: several == nil) else { return }
        c.slides.write(to: board, words: c.words); saved = nil; gather(false); copied = c.slides.count
    }

    // MARK: Looking for words
    func search() { words.run(fields.texts[.words] ?? "", in: first?.search, book: searchesBook ? spot.book : nil) }
    func choose(_ h: BibleSearch.Hit) {
        guard let b = first?.bible else { return }
        words.choose(h); choose(b.place(h.book, h.address.chapter, h.address.verse...h.address.verse)); fields.settle(except: .words)
    }
    func show(_ h: BibleSearch.Hit) { choose(h); show() }
    /// Return on a verse that was found.
    func take(_ h: BibleSearch.Hit) { if picks == nil { show(h) } else { choose(h); pick() } }
    func moveHit(_ d: Int) { stays = nil; _ = words.move(d) }

    // MARK: On the screen
    /// Puts the chosen verses on the screen. `atEnd`: the last slide of a verse that needs several.
    func show(atEnd: Bool = false) {
        guard first != nil, !verses.isEmpty else { return }
        do {
            let d = try slides.deck(spot)
            guard let i = d.slide(of: spot.verses.lowerBound, atEnd: atEnd), model.context.commands.show(cue: d.ids[i], in: d.document) else { problem = "The slide could not be shown."; return }
            problem = nil; saved = nil; onAir = d; place(i, chosen: true); remember()
            if fields.entry != .words { fields.focus(.verse) }
        } catch { problem = error.localizedDescription }
    }
    /// The verse people see at this moment. `air` learns a moment later that it was cleared or that something else is shown.
    private var seen: (Air, VerseSlides.Deck)? {
        guard let air, let onAir, let s = model.context.live.slide, s.cueID == onAir.ids[air.index], s.document?.standardizedFileURL == onAir.document.url.standardizedFileURL else { return nil }
        return (air, onAir)
    }
    /// The next or previous slide after the one on the screen, over the end of a chapter too.
    func step(_ d: Int) {
        guard let (a, shown) = seen else { if d > 0 { show() }; return }
        var on = shown, at = a.index
        if on.key != slides.key, let new = slides.again(a) { (on, at) = new; onAir = on }
        if on.key == slides.key, on.ids.indices.contains(at + d) {
            if model.context.commands.show(cue: on.ids[at + d], in: on.document) { place(at + d) }
        } else if let p = first?.bible.neighbour(a.spot, d) { choose(p); show(atEnd: d < 0) }
    }
    /// The words of a slide are put together differently now: what is on the screen follows.
    func renew() {
        guard let (a, on) = seen, on.key != slides.key, let (d, i) = slides.again(a) else { return }
        onAir = d
        if model.context.commands.show(cue: d.ids[i], in: d.document) { place(i) }
    }
    /// The look changed. The screens follow by themselves, unless the verse on air now needs another number of slides.
    func refit() {
        guard let (a, on) = seen, on.key != slides.key, let (d, i) = slides.again(a), d.slides[i] != on.slides[a.index] || d.places[i] != on.places[a.index] else { return }
        renew()
    }
    /// The slide was changed here, by a remote, or cleared.
    private func follow(_ document: String?, _ cue: String?) {
        guard let d = onAir, document == d.document.url.standardizedFileURL.path, let i = d.ids.firstIndex(where: { $0 == cue }) else { if air != nil { air = nil }; return }
        if air?.index != i { place(i) }
    }
    /// Marks what is on the screen. The choice goes along if it was there before.
    private func place(_ i: Int, chosen: Bool = false) {
        guard let d = onAir else { return }
        let new = Air(spot: d.place(i), part: d.places[i].part, parts: d.places[i].parts, index: i), along = chosen || air?.spot == spot
        if air != new { air = new }
        if along { name(new.spot); fields.refresh() }
    }
    func clear() { model.context.commands.run(.clear(.slide)) }
    private func remember() { let h = title(spot); if model.options.recentPassages.first != h { model.options.recentPassages = Array(([h] + model.options.recentPassages.filter { $0 != h }).prefix(40)) } }
    func forgetHistory() { model.options.recentPassages = [] }

    /// The chosen verses as they will look.
    var sample: ProSlide? { slides.sample(spot)?.slide }
    /// The chosen verses as a presentation in the library, to prepare a sermon.
    func save() {
        guard let p = slides.presentation(spot) else { return }
        do { saved = try model.ws.add(p, to: model.library); problem = nil } catch { problem = error.localizedDescription }
    }
}
