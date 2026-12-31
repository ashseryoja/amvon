import AppKit
import Core

/// The fields over the lists: what stands in them, which one has the keys, and where typing leads. It moves the choice of the page; a field that is left says what is chosen.
@MainActor final class BibleFields: ObservableObject {
    /// In the order Tab goes through them. `words` stands apart.
    enum Entry: Int, CaseIterable, Sendable { case book, chapter, verse, words }
    /// What stands in the fields, and which of them has the keys.
    @Published private(set) var texts: [Entry: String] = [:]
    @Published private(set) var entry: Entry?
    /// Books that fit what is being typed. Nil shows them all.
    @Published private(set) var matches: [BookFinder.Match]?
    /// The text of a field that leads nowhere, and why.
    @Published private(set) var trouble: (entry: Entry, text: String)?
    /// The same psalm has another number in the Bibles of the language that was typed.
    @Published private(set) var hint: (text: String, place: BiblePlace)?
    private unowned let bible: BibleModel // both live as long as the app
    /// The name of the book as it was typed, and whether a chapter was typed after it.
    private var said: String?, saidChapter = false, line = (chapter: false, verse: false)
    private var fields: [Entry: Weak] = [:], wanted: Entry?, early: String?
    private struct Weak { weak var field: NSTextField? }
    init(_ b: BibleModel) { bible = b }

    private var text: LoadedBible? { bible.first }
    private var spot: BiblePlace { bible.spot }
    private func shown(_ e: Entry) -> String { switch e { case .book: bible.book?.name ?? ""; case .chapter: spot.book.isEmpty ? "" : "\(spot.chapter)"; case .verse: spot.book.isEmpty ? "" : spot.numbers; case .words: texts[.words] ?? "" } }
    var window: NSWindow? { fields[.book]?.field?.window }
    private func editor(_ e: Entry) -> NSText? { fields[e]?.field?.currentEditor() }

    // MARK: The keys
    func attach(_ f: NSTextField, _ e: Entry) { fields[e] = Weak(field: f); if wanted == e { DispatchQueue.main.async { [weak self] in if self?.wanted == e { self?.focus(e) } } } }
    /// Moves the keys to a field at once, so that nothing typed quickly after Tab gets lost. `typing`: the text to go on with.
    func focus(_ e: Entry, typing s: String? = nil) {
        guard let f = fields[e]?.field, let w = f.window else { wanted = e; return }
        wanted = nil; f.stringValue = s ?? shown(e)
        w.makeFirstResponder(f) // answers with `entered`
        if s == nil { f.currentEditor()?.selectAll(nil) } else { f.currentEditor()?.selectedRange = NSRange(location: f.stringValue.utf16.count, length: 0) }
    }
    /// A field got the keys, by Tab or by a click.
    func entered(_ e: Entry) { if entry != e { entry = e }; settle(except: e) }
    /// Fields that are left say what is chosen.
    func settle(except e: Entry? = nil) {
        for x in [Entry.book, .chapter, .verse] where x != e { let t = shown(x); if texts[x] != t { texts[x] = t } }
        if e != .book { if matches != nil { matches = nil }; line = (false, false) }
        if let t = trouble, t.entry != e { trouble = nil }
    }
    /// Shows a new choice in the field that has the keys.
    func refresh() {
        settle()
        guard early == nil, let e = entry, e != .words, let f = fields[e]?.field, let editor = f.currentEditor() else { return }
        if f.stringValue != shown(e) { f.stringValue = shown(e) }; editor.selectAll(nil)
    }
    private func refuse(_ e: Entry) { NSSound.beep(); if bible.isOpen { editor(e)?.selectAll(nil) } }
    /// A place was chosen in another way: what was typed before says nothing about it.
    func forget() { said = nil; saidChapter = false; hint = nil; trouble = nil }
    /// Another text was opened.
    func reset() { matches = nil; trouble = nil; hint = nil; if text == nil { texts = [:] } else { settle() } }
    /// Command-C means the verse unless some letters of a field are chosen.
    var copiesVerses: Bool {
        guard text != nil, let e = entry, let t = editor(e) else { return text != nil }
        let n = t.selectedRange.length, whole = n == t.string.utf16.count
        if bible.picks?.isEmpty == false { return n == 0 || whole }
        return e == .words ? n == 0 : trouble == nil && (n == 0 || whole)
    }

    // MARK: Typing
    func type(_ s: String, in e: Entry) {
        texts[e] = s
        guard text != nil else { early = e == .book ? s : nil; return }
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
            if s.last == " " { let t = s.trimmingCharacters(in: .whitespaces); if t.isEmpty || t == spot.numbers { refresh(); bible.go(1); return } }
            typeVerse(s)
        case .words: bible.search()
        }
    }
    /// What was typed while the text was being read counts. False when it was nothing.
    func typeEarly() -> Bool { guard let s = early else { return false }; early = nil; type(s, in: .book); return true }
    /// Letters cannot belong to a number: they begin the name of the next book.
    private func hop(_ s: String) -> Bool {
        let letters = s.filter { !$0.isNumber && $0.isLetter }
        guard !letters.isEmpty else { return false }
        focus(.book, typing: letters); type(letters, in: .book); return true
    }
    private func typeBook(_ s: String) {
        let (name, numbers) = BookFinder.split(s); trouble = nil; hint = nil; line = (false, false)
        guard let b = text, !name.trimmingCharacters(in: .whitespaces).isEmpty else { matches = nil; return }
        let found = b.finder.find(name).filter { m in b.bible.beginning(m.code) != nil }
        matches = found
        guard let f = found.first, let k = b.bible.book(f.code), let start = b.bible.beginning(f.code) else { trouble = (.book, "No such book"); return }
        said = f.said; saidChapter = false; bible.lead(to: start)
        guard !numbers.isEmpty, let r = ReferenceParser.numbers(numbers.trimmingCharacters(in: CharacterSet(charactersIn: " -–—−‑")), single: ReferenceParser.single.contains(f.code) || k.chapters.count == 1)?.first else { return }
        typeChapter("\(r.from.chapter)", in: .book); guard trouble == nil else { return }; line.chapter = true
        if r.from.verse > 0 { take(r.from.verse, r.to.chapter == r.from.chapter ? r.to.verse : .max, in: .book); line.verse = trouble == nil; sayPsalm() }
    }
    private func typeChapter(_ s: String, in e: Entry = .chapter) {
        trouble = nil
        guard let n = Int(s), let k = bible.book, let b = text?.bible else { return }
        guard !k.chapter(n).isEmpty else { trouble = (e, k.chapters.count == 1 ? "\(k.name) has one chapter" : n > k.chapters.count || n < 1 ? "\(k.name) has \(k.chapters.count) chapters" : "\(k.name) \(n) is not in this Bible"); return }
        bible.lead(to: b.place(k.code, n)); saidChapter = true; sayPsalm()
    }
    private func typeVerse(_ s: String) {
        trouble = nil
        guard !s.isEmpty else { return }
        guard let m = s.wholeMatch(of: #/\s*(\d*)\s*(?:([-–—−‑])\s*(\d*))?\s*/#), !(m.1.isEmpty && m.2 == nil) else { trouble = (.verse, "Type a number, or two with a dash"); return }
        let a = Int(m.1) ?? spot.verses.lowerBound, z = m.3.flatMap { Int($0) }
        // “16-1” may still become “16-18”.
        take(a, z.map { $0 < a ? a : $0 } ?? a, in: .verse)
    }
    private func take(_ a: Int, _ z: Int, in e: Entry) {
        guard let b = text?.bible, b.verse(a, of: spot) != nil else { trouble = (e, "\(bible.book?.name ?? "") \(spot.chapter) has \(plural(bible.verses.last?.numbers.upperBound ?? 0, "verse"))"); return }
        bible.name(b.place(spot.book, spot.chapter, a...max(a, z))); if e == .verse { sayPsalm() }
    }
    private func sayPsalm() {
        hint = nil
        guard spot.book == "PSA", saidChapter, let said, let b = text?.bible else { return }
        let isWhole = b.chapter(of: spot).first?.number == spot.verses.lowerBound && spot.verses.count == 1
        let p = isWhole ? Passage(book: "PSA", ranges: [.chapter(spot.chapter)]) : spot.passage
        guard let q = PsalmNumbers.typed(p, name: said, in: b)?.ranges.first else { return }
        let there = b.place("PSA", q.from.chapter, max(1, q.from.verse)...max(1, q.from.verse))
        guard there != spot else { return }
        func numbers(_ s: BiblePlace) -> String { isWhole ? "\(s.chapter)" : "\(s.chapter):\(s.verses.lowerBound)" }
        hint = ("\(said) \(numbers(spot)) of \(LyricParser.script(said) == .cyrillic ? "a Russian Bible" : "other Bibles") is \(numbers(there)) here", there)
    }
    func useHint() { if let h = hint { hint = nil; bible.lead(to: h.place); saidChapter = false; entry == .words ? settle(except: .words) : focus(.verse) } }

    // MARK: Looking for words
    var isSearching: Bool { (texts[.words] ?? "").trimmingCharacters(in: .whitespaces).count > 1 }
    func find(_ s: String) { texts[.words] = s; bible.search(); focus(.words, typing: s) }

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
        case #selector(NSResponder.moveDownAndModifySelection(_:)) where e == .verse: bible.extend(1)
        case #selector(NSResponder.moveUpAndModifySelection(_:)) where e == .verse: bible.extend(-1)
        // With a verse on the screen and nothing typed since, left and right go through the text as they do with slides.
        case #selector(NSResponder.moveRight(_:)) where e == .verse && isUntouched: bible.step(1)
        case #selector(NSResponder.moveLeft(_:)) where e == .verse && isUntouched: bible.step(-1)
        case #selector(NSResponder.pageDown(_:)), #selector(NSResponder.scrollPageDown(_:)): bible.step(1)
        case #selector(NSResponder.pageUp(_:)), #selector(NSResponder.scrollPageUp(_:)): bible.step(-1)
        case #selector(NSResponder.cancelOperation(_:)): cancel(e)
        default: return false
        }
        return true
    }
    private var isUntouched: Bool { bible.picks == nil && bible.air?.spot == spot && texts[.verse] == spot.numbers }
    private func leave(_ e: Entry, forward: Bool) {
        if forward, let t = trouble, t.entry == e { refuse(e); return }
        switch e { case .book: focus(forward ? .chapter : .verse); case .chapter: focus(forward ? .verse : .book); case .verse: focus(forward ? .book : .chapter); case .words: focus(.book) }
    }
    /// Return goes on to the next field until a verse is named, and from there to the screen, or to the other places while several are gathered.
    private func enter(_ e: Entry) {
        switch e {
        case .book: if matches == [] { find(texts[.book] ?? "") } else if trouble != nil { refuse(e) } else if line.verse { showOrPick(then: .book) } else { focus(line.chapter ? .verse : .chapter) }
        case .chapter: if trouble != nil { refuse(e) } else { focus(.verse) }
        case .verse: if trouble != nil { refuse(e) } else { showOrPick(then: .verse) }
        case .words: bible.words.whenFound { [weak self] in if let self { if let h = bible.words.hit { bible.take(h) } else { refuse(e) } } }
        }
    }
    private func showOrPick(then e: Entry) { if bible.picks == nil { bible.show() } else { bible.pick(); focus(e) } }
    private func cancel(_ e: Entry) {
        // With nothing half typed, Escape ends gathering.
        if bible.picks != nil, trouble == nil, e == .words ? !isSearching : matches == nil { bible.gather(false); return }
        if e == .words { texts[.words] = ""; bible.search() }; focus(.book)
    }
    private func move(_ d: Int, in e: Entry) {
        switch e {
        case .book:
            let all = matches?.map(\.code) ?? text?.bible.books.map(\.code) ?? []
            guard let i = all.firstIndex(of: spot.book), all.indices.contains(i + d) else { return }
            let kept = matches; bible.choose(book: all[i + d], keys: false); matches = kept; trouble = nil; if kept == nil { refresh() }
        case .chapter: if let n = bible.book?.chapter(from: spot.chapter, by: d) { bible.choose(chapter: n, keys: false); refresh() }
        case .verse: bible.go(d)
        case .words: bible.words.whenFound { [weak bible] in bible?.moveHit(d) }
        }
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
        guard e.keyCode == 8, held == .command || held == .control, bible.isOpen, let w = bible.fields.window, e.window === w, w.attachedSheet == nil, bible.fields.copiesVerses else { return false }
        if held == .control, NSApp.mainMenu?.performKeyEquivalent(with: e) == true { return true }
        bible.copy(to: board); return true
    }
}
