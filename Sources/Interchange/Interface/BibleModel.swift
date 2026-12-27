import AppKit
import Combine
import SwiftUI
import Core
import ProFormat
import Render

/// The Bible page: a place in the text that is chosen by keys alone, and what of it is on the screen.
@MainActor final class BibleModel: ObservableObject {
    /// The fields, in the order Tab goes through them. `words` stands apart.
    enum Entry: Int, CaseIterable, Sendable { case book, chapter, verse, words }
    struct Spot: Equatable { var book = "", chapter = 1, verses = 1...1 }
    /// A place that people see now.
    struct Air: Equatable { var spot: Spot, part: Int, parts: Int, index: Int }
    /// A chapter opened as a presentation.
    private struct Deck { var key: Key, book: String, chapter: Int, together: ClosedRange<Int>?, document: PresentationDocument, slides: [ScriptureSlide], places: [ChapterSlides.Place], ids: [String] }
    private struct Key: Equatable { var bible: String, second: String?, options: ScriptureOptions, theme: ProSlide?, size: ProSize?, room: ScriptureLook.Room? }

    // MARK: State
    @Published private(set) var first: LoadedBible?
    @Published private(set) var second: LoadedBible?
    @Published private(set) var problem: String?
    @Published private(set) var isAdding = false
    /// What is chosen. The arrows and Return work with this.
    @Published private(set) var spot = Spot() { didSet { if copied != nil { copied = nil }; if stays != spot { stays = nil } } }
    /// A place that was clicked in its list. It is in sight already, so the list must not move under the pointer.
    private(set) var stays: Spot?
    /// Places gathered to be copied together, in the order they were chosen. Nil: one place at a time, as usual.
    @Published private(set) var picks: [Spot]?
    /// How many slides were just put on the pasteboard.
    @Published private(set) var copied: Int?
    @Published private(set) var air: Air?
    /// What stands in the fields, and which of them has the keys.
    @Published private(set) var texts: [Entry: String] = [:]
    @Published private(set) var entry: Entry?
    /// Books that fit what is being typed. Nil shows them all.
    @Published private(set) var matches: [BookFinder.Match]?
    /// The text of a field that leads nowhere, and why.
    @Published private(set) var trouble: (entry: Entry, text: String)?
    /// The same psalm has another number in the Bibles of the language that was typed.
    @Published private(set) var hint: (text: String, spot: Spot)?
    @Published private(set) var hits: [BibleSearch.Hit] = []
    @Published private(set) var total = 0
    @Published private(set) var hit = 0
    @Published var searchesBook = false { didSet { if searchesBook != oldValue { search() } } }
    @Published var saved: URL?
    /// The window with the look of verses is open over the page.
    @Published var editsLook = false

    let model: InterchangeModel // both live as long as the app
    private(set) lazy var site = SiteModel(self)
    private(set) lazy var look = BibleLook(self)
    private lazy var keys = BibleKeys(self)
    private var decks: [Deck] = [], onAir: Deck?, watch: AnyCancellable?, searching: Task<Void, Never>?
    private let live: Part<[String?]>
    /// The name of the book as it was typed, and whether a chapter was typed after it.
    private var said: String?, saidChapter = false, line = (chapter: false, verse: false)
    private var fields: [Entry: Weak] = [:], wanted: Entry?, started = false, early: String?
    private struct Weak { weak var field: NSTextField? }

    init(_ m: InterchangeModel) {
        model = m
        live = Part(m.context.live) { l in [l.slide?.document?.standardizedFileURL.path, l.slide?.cueID] }
        _ = keys
        watch = live.$value.dropFirst().sink { [weak self] v in self?.follow(v[0], v[1]) }
    }
    var options: ScriptureOptions { get { model.options.scripture } set { model.options.scripture = newValue; objectWillChange.send() } }
    func bind<T>(_ k: WritableKeyPath<ScriptureOptions, T>) -> Binding<T> { Binding { self.options[keyPath: k] } set: { self.options[keyPath: k] = $0 } }

    // MARK: Translations
    /// Reads the text once. The app does it soon after the start, so the page opens at once.
    func start() async {
        guard !started else { return }; started = true
        await use(first: model.options.bible ?? model.shelf.list.items.first?.id)
        if let r = model.options.recentPassages.first { open(r) }
        // What was typed while the text was being read counts.
        if let s = early { early = nil; type(s, in: .book) } else { refresh() }
        await use(second: model.options.secondBible)
        if let p = Launch.option("--pick") { gather(true); for x in p.split(separator: ";") { type(String(x), in: .book); pick() } }
        if let l = Launch.option("--look") { look.use(l != "screen"); look.part = .init(rawValue: l) ?? .verse; editsLook = true }
        if let q = Launch.option("--query") { type(q, in: .book); if matches == [] { find(q) } else if Launch.runs { show() } }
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
        matches = nil; trouble = nil; hint = nil; search()
        guard let b = first?.bible else { spot = Spot(); texts = [:]; return }
        if rows(spot).isEmpty || row(spot.verses.lowerBound) == nil { spot = b.books.first { k in k.chapters.contains { !$0.isEmpty } }.map { k in Spot(book: k.code, chapter: (k.chapters.firstIndex { !$0.isEmpty } ?? 0) + 1) } ?? Spot(); spot.verses = whole(spot.verses) }
        settle(except: nil)
    }

    // MARK: Reading the text
    var book: Bible.Book? { first?.bible.book(spot.book) }
    var verses: [Bible.Verse] { rows(spot) }
    private func rows(_ s: Spot) -> [Bible.Verse] { first?.bible.book(s.book)?.chapter(s.chapter) ?? [] }
    private func row(_ n: Int, in s: Spot? = nil) -> Bible.Verse? { rows(s ?? spot).first { $0.number <= n && ($0.end ?? $0.number) >= n } }
    /// Verses that are translated together are chosen together.
    private func whole(_ r: ClosedRange<Int>, in s: Spot? = nil) -> ClosedRange<Int> {
        guard let a = row(r.lowerBound, in: s) ?? rows(s ?? spot).first else { return r }
        let z = row(r.upperBound, in: s) ?? rows(s ?? spot).last ?? a
        return a.number...max(a.number, z.end ?? z.number)
    }
    private func passage(_ s: Spot) -> Passage { Passage(book: s.book, ranges: [.init(.init(s.chapter, s.verses.lowerBound), .init(s.chapter, s.verses.upperBound))]) }
    func title(_ s: Spot) -> String { first?.bible.title(passage(s)) ?? "" }
    private func label(_ r: ClosedRange<Int>) -> String { r.count == 1 ? "\(r.lowerBound)" : "\(r.lowerBound)–\(r.upperBound)" }
    private func text(_ e: Entry) -> String { switch e { case .book: book?.name ?? ""; case .chapter: spot.book.isEmpty ? "" : "\(spot.chapter)"; case .verse: spot.book.isEmpty ? "" : label(spot.verses); case .words: texts[.words] ?? "" } }

    // MARK: Fields
    func attach(_ f: NSTextField, _ e: Entry) { fields[e] = Weak(field: f); if wanted == e { DispatchQueue.main.async { [weak self] in if self?.wanted == e { self?.focus(e) } } } }
    /// Moves the keys to a field at once, so that nothing typed quickly after Tab gets lost. `typing`: the text to go on with.
    func focus(_ e: Entry, typing s: String? = nil) {
        guard let f = fields[e]?.field, let w = f.window else { wanted = e; return }
        wanted = nil; f.stringValue = s ?? text(e)
        w.makeFirstResponder(f) // answers with `entered`
        if s == nil { f.currentEditor()?.selectAll(nil) } else { f.currentEditor()?.selectedRange = NSRange(location: f.stringValue.utf16.count, length: 0) }
    }
    /// A field got the keys, by Tab or by a click.
    func entered(_ e: Entry) { if entry != e { entry = e }; settle(except: e) }
    /// Fields that are left say what is chosen.
    private func settle(except e: Entry?) {
        for x in [Entry.book, .chapter, .verse] where x != e { let t = text(x); if texts[x] != t { texts[x] = t } }
        if e != .book { if matches != nil { matches = nil }; line = (false, false) }
        if let t = trouble, t.entry != e { trouble = nil }
    }
    /// Shows a new choice in the field that has the keys.
    private func refresh() {
        settle(except: nil)
        guard early == nil, let e = entry, e != .words, let f = fields[e]?.field, let editor = f.currentEditor() else { return }
        if f.stringValue != text(e) { f.stringValue = text(e) }; editor.selectAll(nil)
    }
    private func refuse(_ e: Entry) { NSSound.beep(); if model.context.ui.mode == Self.mode { fields[e]?.field?.currentEditor()?.selectAll(nil) } }
    static let mode = "bible"

    // MARK: Typing
    func type(_ s: String, in e: Entry) {
        texts[e] = s
        guard first != nil else { early = e == .book ? s : nil; return }
        switch e {
        case .book: typeBook(s); settle(except: e)
        case .chapter:
            if hop(s) { return }
            let n = String(s.prefix { $0.isNumber }), rest = s.dropFirst(n.count).filter(\.isNumber); typeChapter(n); settle(except: e)
            guard n.count < s.count else { return }
            // “3:16” leads from the chapter to the verse by itself.
            if n.isEmpty || trouble != nil { texts[e] = n; fields[e]?.field?.stringValue = n } else if rest.isEmpty { focus(.verse) } else { focus(.verse, typing: rest); type(rest, in: .verse) }
        case .verse:
            if hop(s) { return }
            // Space goes on to the next verse, as it does with slides.
            if s.last == " " { let t = s.trimmingCharacters(in: .whitespaces); if t.isEmpty || t == label(spot.verses) { refresh(); go(1); return } }
            typeVerse(s)
        case .words: search()
        }
    }
    /// Letters cannot belong to a number: they begin the name of the next book.
    private func hop(_ s: String) -> Bool {
        let letters = s.filter { !$0.isNumber && $0.isLetter }
        guard !letters.isEmpty else { return false }
        focus(.book, typing: letters); type(letters, in: .book); return true
    }
    private func typeBook(_ s: String) {
        let (name, numbers) = BookFinder.split(s); trouble = nil; hint = nil; line = (false, false)
        guard let b = first, !name.trimmingCharacters(in: .whitespaces).isEmpty else { matches = nil; return }
        let found = b.finder.find(name).filter { m in b.bible.book(m.code)?.chapters.contains { !$0.isEmpty } == true }
        matches = found
        guard let f = found.first, let k = b.bible.book(f.code) else { trouble = (.book, "No such book"); return }
        said = f.said; saidChapter = false
        var new = Spot(book: f.code, chapter: (k.chapters.firstIndex { !$0.isEmpty } ?? 0) + 1); new.verses = whole(1...1, in: new)
        if spot != new { spot = new }
        guard !numbers.isEmpty, let r = ReferenceParser.numbers(numbers.trimmingCharacters(in: CharacterSet(charactersIn: " -–—−‑")), single: ReferenceParser.single.contains(f.code) || k.chapters.count == 1)?.first else { return }
        typeChapter("\(r.from.chapter)", in: .book); guard trouble == nil else { return }; line.chapter = true
        if r.from.verse > 0 { pick(r.from.verse, r.to.chapter == r.from.chapter ? r.to.verse : .max, in: .book); line.verse = trouble == nil; sayPsalm() }
    }
    private func typeChapter(_ s: String, in e: Entry = .chapter) {
        trouble = nil
        guard let n = Int(s), let k = book else { return }
        guard !k.chapter(n).isEmpty else { trouble = (e, k.chapters.count == 1 ? "\(k.name) has one chapter" : n > k.chapters.count || n < 1 ? "\(k.name) has \(k.chapters.count) chapters" : "\(k.name) \(n) is not in this Bible"); return }
        var new = Spot(book: k.code, chapter: n); new.verses = whole(1...1, in: new); spot = new; saidChapter = true; sayPsalm()
    }
    private func typeVerse(_ s: String) {
        trouble = nil
        guard !s.isEmpty else { return }
        guard let m = s.wholeMatch(of: #/\s*(\d*)\s*(?:([-–—−‑])\s*(\d*))?\s*/#), !(m.1.isEmpty && m.2 == nil) else { trouble = (.verse, "Type a number, or two with a dash"); return }
        let a = Int(m.1) ?? spot.verses.lowerBound, z = m.3.flatMap { Int($0) }
        // “16-1” may still become “16-18”.
        pick(a, z.map { $0 < a ? a : $0 } ?? a, in: .verse)
    }
    private func pick(_ a: Int, _ z: Int, in e: Entry) {
        guard row(a) != nil else { trouble = (e, "\(book?.name ?? "") \(spot.chapter) has \(plural(rows(spot).last.map { $0.end ?? $0.number } ?? 0, "verse"))"); return }
        spot.verses = whole(a...max(a, z)); if e == .verse { sayPsalm() }
    }
    private func sayPsalm() {
        hint = nil
        guard spot.book == "PSA", saidChapter, let said, let b = first?.bible else { return }
        let isWhole = rows(spot).first?.number == spot.verses.lowerBound && spot.verses.count == 1
        let p = isWhole ? Passage(book: "PSA", ranges: [.chapter(spot.chapter)]) : passage(spot)
        guard let q = PsalmNumbers.typed(p, name: said, in: b)?.ranges.first else { return }
        var there = Spot(book: "PSA", chapter: q.from.chapter); there.verses = whole(max(1, q.from.verse)...max(1, q.from.verse), in: there)
        guard there != spot else { return }
        func numbers(_ s: Spot) -> String { isWhole ? "\(s.chapter)" : "\(s.chapter):\(s.verses.lowerBound)" }
        hint = ("\(said) \(numbers(spot)) of \(LyricParser.script(said) == .cyrillic ? "a Russian Bible" : "other Bibles") is \(numbers(there)) here", there)
    }
    func useHint() { if let h = hint { hint = nil; spot = h.spot; saidChapter = false; entry == .words ? settle(except: .words) : focus(.verse) } }

    // MARK: Keys
    /// Answers a key pressed in a field. False leaves it to the field.
    func press(_ s: Selector, in e: Entry) -> Bool {
        switch s {
        case #selector(NSResponder.insertTab(_:)): leave(e, forward: true)
        case #selector(NSResponder.insertBacktab(_:)): leave(e, forward: false)
        case #selector(NSResponder.insertNewline(_:)): enter(e)
        case #selector(NSResponder.insertNewlineIgnoringFieldEditor(_:)): if hint == nil { return false }; useHint()
        case #selector(NSResponder.moveDown(_:)): move(1, in: e)
        case #selector(NSResponder.moveUp(_:)): move(-1, in: e)
        case #selector(NSResponder.moveDownAndModifySelection(_:)) where e == .verse: extend(1)
        case #selector(NSResponder.moveUpAndModifySelection(_:)) where e == .verse: extend(-1)
        // With a verse on the screen and nothing typed since, left and right go through the text as they do with slides.
        case #selector(NSResponder.moveRight(_:)) where e == .verse && isUntouched && picks == nil: step(1)
        case #selector(NSResponder.moveLeft(_:)) where e == .verse && isUntouched && picks == nil: step(-1)
        case #selector(NSResponder.pageDown(_:)), #selector(NSResponder.scrollPageDown(_:)): step(1)
        case #selector(NSResponder.pageUp(_:)), #selector(NSResponder.scrollPageUp(_:)): step(-1)
        case #selector(NSResponder.cancelOperation(_:)): cancel(e)
        default: return false
        }
        return true
    }
    private var isUntouched: Bool { air?.spot == spot && texts[.verse] == label(spot.verses) }
    private func leave(_ e: Entry, forward: Bool) {
        if forward, let t = trouble, t.entry == e { refuse(e); return }
        switch e { case .book: focus(forward ? .chapter : .verse); case .chapter: focus(forward ? .verse : .book); case .verse: focus(forward ? .book : .chapter); case .words: focus(.book) }
    }
    /// Return goes on to the next field until a verse is named, and from there to the screen, or to the other places while several are gathered.
    private func enter(_ e: Entry) {
        switch e {
        case .book: if matches == [] { find(texts[.book] ?? "") } else if trouble != nil { refuse(e) } else if line.verse { if picks == nil { show() } else { pick(); focus(.book) } } else { focus(line.chapter ? .verse : .chapter) }
        case .chapter: if trouble != nil { refuse(e) } else { focus(.verse) }
        case .verse: if trouble != nil { refuse(e) } else if picks == nil { show() } else { pick(); focus(.verse) }
        case .words: if !hits.indices.contains(hit) { refuse(e) } else if picks == nil { show(hits[hit]) } else { pick(hits[hit]); pick() }
        }
    }
    private func cancel(_ e: Entry) {
        // With nothing half typed, Escape ends gathering.
        if picks != nil, trouble == nil, e == .words ? !isSearching : matches == nil { gather(false); return }
        if e == .words { texts[.words] = ""; search() }; focus(.book)
    }
    private func move(_ d: Int, in e: Entry) {
        switch e {
        case .book:
            let all = matches?.map(\.code) ?? first?.bible.books.map(\.code) ?? []
            guard let i = all.firstIndex(of: spot.book) else { return }
            if all.indices.contains(i + d) { let kept = matches; choose(book: all[i + d], keys: false); matches = kept; trouble = nil; if kept == nil { refresh() } }
        case .chapter:
            guard let k = book else { return }
            var n = spot.chapter + d; while k.chapters.indices.contains(n - 1), k.chapter(n).isEmpty { n += d }
            if k.chapters.indices.contains(n - 1) { choose(chapter: n, keys: false); refresh() }
        case .verse: go(d)
        case .words: if hits.indices.contains(hit + d) { stays = nil; hit += d }
        }
    }

    // MARK: Choosing
    /// `keys`: the field for what comes next gets the keys.
    func choose(book code: String, keys: Bool = true) {
        guard let k = first?.bible.book(code), let c = k.chapters.firstIndex(where: { !$0.isEmpty }) else { return }
        var new = Spot(book: code, chapter: c + 1); new.verses = whole(1...1, in: new); forgetTyped(); spot = new
        if keys { focus(.chapter) }
    }
    func choose(chapter n: Int, keys: Bool = true) {
        guard book?.chapter(n).isEmpty == false else { return }
        var new = Spot(book: spot.book, chapter: n); new.verses = whole(1...1, in: new); forgetTyped(); spot = new
        if keys { focus(.verse) }
    }
    func choose(verse n: Int, upTo: Bool = false) {
        let a = spot.verses; forgetTyped()
        spot.verses = whole(upTo ? min(n, a.lowerBound)...max(n, n < a.lowerBound ? a.upperBound : n) : n...n); focus(.verse)
    }
    private func forgetTyped() { said = nil; saidChapter = false; hint = nil; trouble = nil }
    /// The next or previous verse. The screen goes along when it shows the chosen one.
    func go(_ d: Int) { if picks == nil, air?.spot == spot { step(d) } else if let s = neighbour(spot, d) { forgetTyped(); spot = s; refresh() } }
    private func extend(_ d: Int) {
        let all = verses, r = spot.verses
        guard let i = all.lastIndex(where: { $0.number <= r.upperBound }), all.indices.contains(i + d), all[i + d].number >= r.lowerBound else { return }
        spot.verses = r.lowerBound...max(all[i + d].number, all[i + d].end ?? 0); refresh()
    }
    private func neighbour(_ s: Spot, _ d: Int) -> Spot? {
        let all = rows(s)
        if d > 0 ? all.contains(where: { $0.number > s.verses.upperBound }) : all.contains(where: { ($0.end ?? $0.number) < s.verses.lowerBound }) {
            let v = d > 0 ? all.first { $0.number > s.verses.upperBound }! : all.last { ($0.end ?? $0.number) < s.verses.lowerBound }!
            return Spot(book: s.book, chapter: s.chapter, verses: v.number...max(v.number, v.end ?? 0))
        }
        guard let k = first?.bible.book(s.book) else { return nil }
        var n = s.chapter + d; while k.chapters.indices.contains(n - 1), k.chapter(n).isEmpty { n += d }
        guard k.chapters.indices.contains(n - 1), let v = d > 0 ? k.chapter(n).first : k.chapter(n).last else { return nil }
        return Spot(book: s.book, chapter: n, verses: v.number...max(v.number, v.end ?? 0))
    }
    /// A reference from the list of earlier ones.
    @discardableResult func open(_ reference: String) -> Bool {
        guard let b = first, let p = ReferenceParser.parse(reference, names: b.names).passages.first, let r = p.ranges.first else { return false }
        var new = Spot(book: p.book, chapter: r.from.chapter); guard !rows(new).isEmpty else { return false }
        new.verses = whole(max(1, r.from.verse)...max(1, r.from.verse, r.to.chapter == r.from.chapter ? r.to.verse : .max), in: new)
        forgetTyped(); spot = new; settle(except: entry == .words ? .words : nil); return true
    }

    // MARK: Several places
    func gather(_ on: Bool) { guard on != (picks != nil) else { return }; picks = on ? [] : nil; copied = nil }
    /// Adds the chosen place to the others, or takes it out again.
    func pick() { if let p = picks, !rows(spot).isEmpty { left(Self.toggled(spot, in: p)) } }
    /// Taking out the last place ends gathering.
    private func left(_ p: [Spot]) { picks = p.isEmpty ? nil : p }
    /// A click with Command gathers without the button. A plain click only gathers when that was asked for.
    func pick(_ m: NSEvent.ModifierFlags) { if m.contains(.command) { gather(true) }; pick() }
    /// Two clicks bring a verse to the screen, but not while places are gathered.
    var showsOnDoubleClick: Bool { picks == nil && !NSEvent.modifierFlags.contains(.command) }
    func click(verse n: Int, _ m: NSEvent.ModifierFlags = []) { choose(verse: n, upTo: m.contains(.shift)); stays = spot; pick(m) }
    func click(book code: String) { let isWhole = matches == nil; choose(book: code); if isWhole { stays = spot } }
    func unpick(_ s: Spot) { if let p = picks { left(p.filter { $0 != s }) } }
    var isPicked: Bool { picks.map { Self.has(spot, $0) } ?? false }
    /// The verses of the open chapter that are among the gathered places.
    var picked: [ClosedRange<Int>] { picks?.filter { $0.book == spot.book && $0.chapter == spot.chapter }.map(\.verses) ?? [] }
    static func has(_ s: Spot, _ list: [Spot]) -> Bool { list.contains { $0.book == s.book && $0.chapter == s.chapter && $0.verses.contains(s.verses.lowerBound) && $0.verses.contains(s.verses.upperBound) } }
    /// Verses next to each other make one place. Taking one out of the middle leaves two.
    static func toggled(_ s: Spot, in list: [Spot]) -> [Spot] {
        func near(_ r: Spot) -> Bool { r.book == s.book && r.chapter == s.chapter && r.verses.lowerBound <= s.verses.upperBound + 1 && r.verses.upperBound >= s.verses.lowerBound - 1 }
        if has(s, list) {
            return list.flatMap { r -> [Spot] in
                guard near(r), r.verses.overlaps(s.verses) else { return [r] }
                var a = r, z = r, out: [Spot] = []
                if r.verses.lowerBound < s.verses.lowerBound { a.verses = r.verses.lowerBound...s.verses.lowerBound - 1; out.append(a) }
                if r.verses.upperBound > s.verses.upperBound { z.verses = s.verses.upperBound + 1...r.verses.upperBound; out.append(z) }
                return out
            }
        }
        var new = s, out: [Spot] = [], at: Int?
        for r in list {
            if near(r) { new.verses = min(new.verses.lowerBound, r.verses.lowerBound)...max(new.verses.upperBound, r.verses.upperBound); at = at ?? out.count } else { out.append(r) }
        }
        out.insert(new, at: at ?? out.count); return out
    }
    /// Puts the gathered places, or the chosen one, on the pasteboard: as slides in the look of verses for any presentation, as words for other programs.
    func copy(to board: NSPasteboard = .general) {
        guard let b = first?.bible, !rows(spot).isEmpty else { return }
        let list = picks.flatMap { $0.isEmpty ? nil : $0 } ?? [spot]; var cues: [ProCue] = [], words: [String] = [], d = builder; d.fits = true
        for s in list {
            let all = rows(s).filter { s.verses.contains($0.number) }; var o = slideOptions
            if picks?.isEmpty != false { o.versesPerSlide = max(o.versesPerSlide, all.count) } // together, as on the screen
            for x in Scripture.slides(passage(s), in: b, with: second?.bible, options: o, excess: excess) { var c = Scripture.cue(x, o, d); c.isScripture = true; if !x.title.isEmpty { c.label = ProLabel(x.title) }; cues.append(c) }
            words.append(all.map(\.text).joined(separator: " ") + "\n" + title(s))
        }
        guard let clip = SlideClip(cues, name: list.count == 1 ? title(list[0]) : "Bible") else { return }
        clip.write(to: board, words: words.joined(separator: "\n\n")); saved = nil; picks = nil; copied = clip.count
    }
    /// Command-C means the verse unless some letters of a field are chosen.
    var copiesVerses: Bool {
        guard first != nil, let e = entry, let t = fields[e]?.field?.currentEditor() else { return first != nil }
        let n = t.selectedRange.length, whole = n == t.string.utf16.count
        if picks?.isEmpty == false { return n == 0 || whole }
        return e == .words ? n == 0 : trouble == nil && (n == 0 || whole)
    }
    var window: NSWindow? { fields[.book]?.field?.window }

    // MARK: Looking for words
    func find(_ s: String) { texts[.words] = s; search(); focus(.words, typing: s) }
    private func search() {
        searching?.cancel(); hit = 0
        let words = (texts[.words] ?? "").trimmingCharacters(in: .whitespacesAndNewlines)
        guard words.count > 1, let s = first?.search else { if !hits.isEmpty || total > 0 { hits = []; total = 0 }; return }
        let only = searchesBook ? spot.book : nil
        searching = Task { [weak self] in
            try? await Task.sleep(for: .milliseconds(60)); if Task.isCancelled { return }
            let found = await Task.detached(priority: .userInitiated) { s.search(words, in: only) }.value
            if !Task.isCancelled { self?.hits = found.hits; self?.total = found.total }
        }
    }
    var isSearching: Bool { (texts[.words] ?? "").trimmingCharacters(in: .whitespaces).count > 1 }
    func pick(_ h: BibleSearch.Hit) {
        if let i = hits.firstIndex(of: h) { hit = i }
        var new = Spot(book: h.book, chapter: h.address.chapter); new.verses = whole(h.address.verse...h.address.verse, in: new); forgetTyped(); spot = new; settle(except: .words)
    }
    func click(_ h: BibleSearch.Hit, _ m: NSEvent.ModifierFlags = []) {
        pick(h); stays = spot; pick(m)
    }
    func show(_ h: BibleSearch.Hit) { pick(h); show() }

    // MARK: On the screen
    private var key: Key { Key(bible: first?.info.fingerprint ?? "", second: second?.info.fingerprint, options: slideOptions, theme: look.isOwn ? nil : model.ws.themeSlide(options.theme), size: look.used?.size, room: ScriptureLook.room(look.used)) }
    /// With a look of its own the reference always has a box.
    private var slideOptions: ScriptureOptions { var o = options; o.look = nil; o.usesLook = nil; if look.used != nil, o.reference != .none { o.reference = .box }; return o }
    /// With letters that must not get smaller, long verses take as many slides as they need. A box too low for a single line helps nobody, so then nothing is divided.
    private var excess: Scripture.Excess? {
        guard let l = look.used, let e = Theming.excess(in: l, across: options.sideBySide), e(["A"]) <= 1 else { return nil }
        return e
    }
    /// The screens put the look on by themselves, so a chapter is ready sooner without it, and a change of the look leaves it as it is.
    private var airBuilder: DeckBuilder { guard let l = look.used else { return builder }; var b = DeckBuilder(groups: model.ws.groupColors.items); b.size = l.size; return b }
    private var builder: DeckBuilder { var b = DeckBuilder(theme: model.ws.themeSlide(options.theme), groups: model.ws.groupColors.items); b.look = look.used; return b }
    /// The chapter as a presentation. Verses divided in the same way use the same one, so going through a chapter writes nothing.
    private func deck(_ s: Spot) throws -> Deck {
        let k = key
        if let i = decks.firstIndex(where: { d in d.key == k && d.book == s.book && d.chapter == s.chapter && d.together == together(s) && d.places.contains { $0.part == 1 && $0.verses.lowerBound == s.verses.lowerBound } }) { let d = decks.remove(at: i); decks.insert(d, at: 0); return d }
        guard let b = first?.bible, let name = b.book(s.book)?.name else { throw CocoaError(.fileNoSuchFile) }
        let c = Scripture.chapter(s.chapter, of: s.book, chosen: together(s) ?? s.verses.lowerBound...s.verses.lowerBound, in: b, with: second?.bible, options: k.options, excess: excess), title = "\(name) \(s.chapter)"
        let p = Scripture.presentation(title, [(title, c.slides)], options: k.options, builder: airBuilder, from: (Passage(book: s.book, ranges: [.chapter(s.chapter)]), b))
        let d = Deck(key: k, book: s.book, chapter: s.chapter, together: together(s), document: try PassageFiles.open(p, context: model.context), slides: c.slides, places: c.places, ids: p.cues.map(\.id))
        decks = Array(([d] + decks).prefix(6)); return d
    }
    /// Verses asked for together fill a slide of their own. Otherwise slides take as many as the options say.
    private func together(_ s: Spot) -> ClosedRange<Int>? { let n = rows(s).filter { s.verses.contains($0.number) }.count; return n < 2 || n == options.versesPerSlide ? nil : s.verses }
    /// Puts the chosen verses on the screen. `atEnd`: the last slide of a verse that needs several.
    func show(atEnd: Bool = false) {
        guard first != nil, !rows(spot).isEmpty else { return }
        do {
            let d = try deck(spot), i = atEnd ? d.places.lastIndex { $0.verses.contains(spot.verses.lowerBound) } : d.places.firstIndex { $0.verses.contains(spot.verses.lowerBound) }
            guard let i, model.context.commands.show(cue: d.ids[i], in: d.document) else { problem = "The slide could not be shown."; return }
            problem = nil; saved = nil; onAir = d; place(i, chosen: true); remember()
            if entry != .words { focus(.verse) }
        } catch { problem = error.localizedDescription }
    }
    /// The next or previous slide after the one on the screen, over the end of a chapter too.
    func step(_ d: Int) {
        guard let a = air, var on = onAir else { if d > 0 { show() }; return }
        var at = a.index
        if on.key != key, let new = again(a) { (on, at) = new; onAir = on }
        if on.key == key, on.ids.indices.contains(at + d) {
            if model.context.commands.show(cue: on.ids[at + d], in: on.document) { place(at + d) }
        } else if let s = neighbour(a.spot, d) { forgetTyped(); spot = s; show(atEnd: d < 0) }
    }
    /// The place that is on the screen, on the slides as they are made now.
    private func again(_ a: Air) -> (Deck, Int)? {
        guard let d = try? deck(a.spot), let i = d.places.firstIndex(where: { $0.verses == a.spot.verses && $0.part == a.part }) ?? d.places.firstIndex(where: { $0.verses.contains(a.spot.verses.lowerBound) }) else { return nil }
        return (d, i)
    }
    /// The words of a slide were put together differently: what is on the screen follows.
    func renew() {
        guard let a = air, let on = onAir, on.key != key, let (d, i) = again(a) else { return }
        onAir = d
        if model.context.commands.show(cue: d.ids[i], in: d.document) { place(i) }
    }
    /// The look changed. The screens follow by themselves, unless the verse on air now needs another number of slides.
    func refit() {
        guard let a = air, let on = onAir, on.key != key, let (d, i) = again(a), d.slides[i] != on.slides[a.index] || d.places[i] != on.places[a.index] else { return }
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
        let p = d.places[i], new = Air(spot: Spot(book: d.book, chapter: d.chapter, verses: p.verses), part: p.part, parts: p.parts, index: i), along = chosen || air?.spot == spot
        if air != new { air = new }
        if along { if spot != new.spot { spot = new.spot }; refresh() }
    }
    func clear() { model.context.commands.run(.clear(.slide)) }
    private func remember() { let h = title(spot); if model.options.recentPassages.first != h { model.options.recentPassages = Array(([h] + model.options.recentPassages.filter { $0 != h }).prefix(40)) } }
    func forgetHistory() { model.options.recentPassages = [] }

    /// The chosen verses as they will look, for the slide options.
    var sample: ProSlide? { sample(spot)?.slide }
    /// The first slide of these verses, and how many they take.
    func sample(_ spot: Spot) -> (slide: ProSlide, parts: Int)? {
        var o = slideOptions; o.versesPerSlide = max(o.versesPerSlide, spot.verses.count)
        guard let b = first?.bible else { return nil }
        let all = Scripture.slides(passage(spot), in: b, with: second?.bible, options: o, excess: excess); var d = builder; d.fits = true
        guard let s = all.first, let slide = Scripture.cue(s, o, d).slide else { return nil }
        return (look.used != nil ? slide : Theming.fit(model.ws.themeSlide(model.lookTheme), to: slide), all.count)
    }
    /// The shortest and the longest verse of the open chapter, to see what limits of the size do.
    func extreme(longest: Bool) -> Spot { let v = longest ? verses.max { $0.text.count < $1.text.count } : verses.min { $0.text.count < $1.text.count }; return v.map { Spot(book: spot.book, chapter: spot.chapter, verses: $0.number...max($0.number, $0.end ?? 0)) } ?? spot }
    /// The chosen verses as a presentation in the library, to prepare a sermon.
    func save() {
        guard let b = first?.bible else { return }
        let p = passage(spot), t = b.title(p), s = Scripture.slides(p, in: b, with: second?.bible, options: slideOptions, excess: excess)
        do { saved = try model.ws.add(Scripture.presentation(t, [(t, s)], options: slideOptions, builder: builder, from: (p, b)), to: model.library); problem = nil } catch { problem = error.localizedDescription }
    }
}

/// Copying on the Bible page. The keys are known by their place, because the layout may be Armenian or Russian.
@MainActor final class BibleKeys {
    private unowned let bible: BibleModel // both live as long as the app
    private var monitor: Any?
    init(_ b: BibleModel) { bible = b; monitor = NSEvent.addLocalMonitorForEvents(matching: .keyDown) { [weak self] e in MainActor.assumeIsolated { self?.take(e) == true } ? nil : e } }
    deinit { if let monitor { NSEvent.removeMonitor(monitor) } }
    func take(_ e: NSEvent, board: NSPasteboard = .general) -> Bool {
        let held = e.modifierFlags.intersection([.command, .control, .option, .shift])
        guard e.keyCode == 8, held == .command || held == .control, bible.model.context.ui.mode == BibleModel.mode, let w = bible.window, e.window === w, w.attachedSheet == nil, bible.copiesVerses else { return false }
        if held == .control, NSApp.mainMenu?.performKeyEquivalent(with: e) == true { return true }
        bible.copy(to: board); return true
    }
}
