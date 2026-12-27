import SwiftUI
import Core
import ProFormat
import Render

@MainActor final class BibleModel: ObservableObject {
    /// A reference such as “John 3:16”, or words to look for.
    @Published var query = "" { didSet { if query != oldValue { picked = nil; think() } } }
    @Published private(set) var first: LoadedBible?
    @Published private(set) var second: LoadedBible?
    @Published private(set) var problem: String?
    @Published private(set) var isAdding = false
    @Published private(set) var suggestions: [String] = []
    /// A book was named without a chapter.
    @Published private(set) var book: Bible.Book?
    @Published private(set) var hits: [BibleSearch.Hit] = []
    @Published private(set) var total = 0
    @Published private(set) var slides: [ExportSlide] = []
    @Published private(set) var titles: [String] = []
    @Published private(set) var heading = ""
    /// Said when a psalm was typed in the numbers of another tradition.
    @Published private(set) var note: String?
    @Published var selected: Int?
    @Published var saved: URL?
    private var typed: [Passage] = [], picked: [Passage]?, presentation: ProPresentation?, document: PresentationDocument?, searching: Task<Void, Never>?
    let model: InterchangeModel // both live as long as the app
    private(set) lazy var site = SiteModel(self)
    init(_ m: InterchangeModel) { model = m }
    var options: ScriptureOptions { get { model.options.scripture } set { model.options.scripture = newValue; build() } }
    func bind<T>(_ k: WritableKeyPath<ScriptureOptions, T>) -> Binding<T> { Binding { self.options[keyPath: k] } set: { self.options[keyPath: k] = $0 } }

    // MARK: Translations
    func start() async {
        await use(first: model.options.bible ?? model.shelf.list.items.first?.id)
        await use(second: model.options.secondBible)
        if query.isEmpty, let q = Launch.option("--query") { query = q; if Launch.runs { show(0) } }
    }
    private func load(_ id: UUID?) async -> LoadedBible? {
        guard let id, model.shelf.list.items.contains(where: { $0.id == id }) else { return nil }
        do { let b = try await model.shelf.load(id); problem = nil; return b } catch { problem = error.localizedDescription; return nil }
    }
    func use(first id: UUID?) async { let b = await load(id); first = b; if model.options.bible != b?.info.id { model.options.bible = b?.info.id }; if second?.info.id == b?.info.id { second = nil; model.options.secondBible = nil }; think() }
    func use(second id: UUID?) async { let b = id == first?.info.id ? nil : await load(id); second = b; if model.options.secondBible != b?.info.id { model.options.secondBible = b?.info.id }; build() }
    /// A new translation is opened at once: next to the open one if it is in another language, otherwise in its place.
    func take(_ i: BibleInfo) async { if let f = first, second == nil, f.bible.language != i.language { await use(second: i.id) } else if second?.info.id != i.id { await use(first: i.id) } }
    /// The text of a translation was replaced. What is on air stays as it is.
    func reload(_ id: UUID) async { if first?.info.id == id { first = await load(id); think() }; if second?.info.id == id { second = await load(id); build() } }
    func add(_ urls: [URL]) async {
        guard !isAdding else { return }
        isAdding = true; defer { isAdding = false }
        for u in urls { do { let r = try await model.shelf.add(u); problem = nil; if first == nil { await use(first: r.info.id) } else if r.isNew, second == nil { await use(second: r.info.id) } } catch { problem = error.localizedDescription } }
    }
    func choose() async { await add(await model.choose("Choose a Bible: a ProPresenter module (bible.db3), USFM, OSIS, Zefania XML or SoftProjector. A folder with one file per book works too.", button: "Add", extensions: BibleFile.extensions, folders: true, many: true)) }
    func remove(_ i: BibleInfo) async { model.shelf.remove(i.id); if second?.info.id == i.id { await use(second: nil) }; if first?.info.id == i.id { await use(first: model.shelf.list.items.first?.id) } }

    // MARK: Finding
    private func think() {
        searching?.cancel()
        guard let b = first else { typed = []; suggestions = []; book = nil; hits = []; total = 0; note = nil; build(); return }
        let r = ReferenceParser.parse(query, names: b.names + (second?.names ?? []))
        note = nil
        typed = zip(r.passages, r.names).map { p, name in
            guard let q = PsalmNumbers.typed(p, name: name, in: b.bible) else { return p }
            note = "\(name) \(p.numbers) is \(q.numbers) in this Bible"; return q
        }.filter { !$0.ranges.isEmpty && !b.bible.verses($0).isEmpty }
        if typed.isEmpty { note = nil }
        book = typed.isEmpty ? r.passages.first.flatMap { b.bible.book($0.book) } : nil
        suggestions = typed.isEmpty && book == nil ? r.suggestions.filter { b.bible.book($0) != nil } : []
        // Words are looked for when the text is no reference, or could be a name used in the text as well.
        let words = query.trimmingCharacters(in: .whitespacesAndNewlines)
        if typed.isEmpty, words.count > 1 {
            searching = Task { [weak self] in
                try? await Task.sleep(for: .milliseconds(120)); if Task.isCancelled { return }
                let s = b.search, found = await Task.detached(priority: .userInitiated) { s.search(words) }.value
                if !Task.isCancelled { self?.hits = found.hits; self?.total = found.total }
            }
        } else { hits = []; total = 0 }
        build()
    }
    func pick(_ h: BibleSearch.Hit) { picked = [Passage(book: h.book, ranges: [.init(h.address, h.address)])]; build() }
    func pick(book code: String) { query = first?.bible.book(code)?.name ?? code }
    func pick(chapter n: Int) { if let b = book { query = "\(b.name) \(n)" } }
    func isPicked(_ h: BibleSearch.Hit) -> Bool { picked?.first?.book == h.book && picked?.first?.ranges.first?.from == h.address }
    private var passages: [Passage] { picked ?? typed }
    /// The verse after the last one joins the passage.
    var following: Passage? {
        guard let b = first?.bible, var p = passages.last, let last = b.verses(p).last, let book = b.book(p.book) else { return nil }
        let all = book.chapter(last.address.chapter)
        let next = all.first { $0.number > last.address.verse }.map { VerseAddress(last.address.chapter, $0.number) } ?? (book.chapter(last.address.chapter + 1).first.map { VerseAddress(last.address.chapter + 1, $0.number) })
        guard let next else { return nil }
        p.ranges[p.ranges.count - 1].to = next
        return p
    }
    /// The chapter around the passage, to step to a neighbouring verse or take in more of them.
    var chapter: (title: String, verses: [Bible.Verse], chosen: Set<Int>)? {
        guard picked == nil, passages.count == 1, let b = first?.bible, let p = passages.first, let from = b.verses(p).first?.address.chapter, let book = b.book(p.book) else { return nil }
        return ("\(book.name) \(from)", book.chapter(from), Set(b.verses(p).filter { $0.address.chapter == from }.map(\.verse.number)))
    }
    func pick(verse n: Int, upTo: Bool) {
        guard let c = chapter else { return }
        let from = upTo ? min(n, c.chosen.min() ?? n) : n
        query = "\(c.title):\(from)" + (from == n ? "" : "–\(n)")
    }
    func extend() { if let p = following { let all = passages.dropLast() + [p]; if picked != nil { picked = Array(all); build() } else if let b = first?.bible { query = all.map { b.title($0) }.joined(separator: "; ") } } }

    // MARK: Slides
    func build() {
        presentation = nil; document = nil; saved = nil
        guard let b = first?.bible else { slides = []; titles = []; heading = ""; selected = nil; return }
        let o = options, parts = passages.map { p in (title: b.title(p), slides: Scripture.slides(p, in: b, with: second?.bible, options: o)) }.filter { !$0.slides.isEmpty }
        heading = parts.map(\.title).joined(separator: "; ")
        guard !parts.isEmpty else { slides = []; titles = []; selected = nil; return }
        let p = Scripture.presentation(heading, parts, options: o, builder: DeckBuilder(theme: model.ws.themeSlide(o.theme), groups: model.ws.groupColors.items))
        presentation = p; titles = parts.flatMap { $0.slides.map(\.title) }
        slides = Exporter.slides(p, theme: model.ws.themeSlide(model.lookTheme)); selected = 0
    }
    /// Another look gives the same slides another style.
    func restyle() { if let p = presentation { slides = Exporter.slides(p, theme: model.ws.themeSlide(model.lookTheme)) } }
    /// The slide of this passage that people see now.
    func liveIndex(_ live: LiveState) -> Int? {
        guard let d = document, let s = live.slide, s.document?.standardizedFileURL == d.url.standardizedFileURL else { return nil }
        return d.content.cues.firstIndex { $0.id == s.cueID }
    }
    func show(_ i: Int) {
        guard let p = presentation, p.cues.indices.contains(i) else { return }
        do {
            let d = try document ?? PassageFiles.open(p, context: model.context); document = d
            if model.context.commands.show(cue: d.content.cues[i].id, in: d) { selected = i; problem = nil; remember() } else { problem = "The slide could not be shown." }
        } catch { problem = error.localizedDescription }
    }
    func step(_ by: Int) { let now = liveIndex(model.context.live) ?? (by > 0 ? -1 : slides.count); if slides.indices.contains(now + by) { show(now + by) } }
    func save() {
        guard let p = presentation else { return }
        do { saved = try model.ws.add(p, to: model.library); problem = nil; remember() } catch { problem = error.localizedDescription }
    }
    private func remember() { let h = heading; model.options.recentPassages = Array(([h] + model.options.recentPassages.filter { $0 != h }).prefix(12)) }
}

struct BibleWindow: View {
    @ObservedObject var model: InterchangeModel
    @ObservedObject var bible: BibleModel
    @ObservedObject var live: LiveState
    @ObservedObject var site: SiteModel
    @FocusState private var typing: Bool
    @State private var showsOptions = false
    @State private var hovering = false
    @State private var removing: BibleInfo?
    init(_ m: InterchangeModel) { model = m; bible = m.bible; live = m.context.live; site = m.bible.site }
    private var shelf: [BibleInfo] { model.shelf.list.items }
    var body: some View {
        Group {
            if site.isOpen { BibleSitePage(model: model, site: site) } else if shelf.isEmpty {
                EmptyState("book.closed", bible.isAdding ? "Reading the text" : "No Bible yet", hint: bible.problem ?? "Take the text from your website, or open a file: ProPresenter module, USFM, OSIS, Zefania XML or .spb.") {
                    Button("Get from website") { site.open() }.buttonStyle(.ds(.primary)).disabled(bible.isAdding)
                    Button("Open a file…") { Task { await bible.choose() } }.buttonStyle(.ds(.outline)).disabled(bible.isAdding)
                }
            } else {
                HStack(spacing: 0) { finder.frame(width: 320); Hairline(vertical: true); result.frame(maxWidth: .infinity, maxHeight: .infinity) }
            }
        }.takesFiles($hovering) { u in Task { await bible.add(u) } }
            .task { await model.loadThemes(); await bible.start(); typing = true }
            .onChange(of: model.lookTheme) { bible.restyle() }
            .confirmationDialog("Remove “\(removing?.name ?? "")”?", isPresented: Binding { removing != nil } set: { if !$0 { removing = nil } }) { Button("Remove", role: .destructive) { if let r = removing { Task { await bible.remove(r) } } }; Button("Cancel", role: .cancel) {} } message: { Text("Its file goes to the Trash. Presentations made from it stay.") }
    }
    private func menu(_ current: BibleInfo?, _ none: String?, _ use: @escaping (UUID?) -> Void) -> some View {
        DropMenu(current?.name ?? none ?? "Choose a text", symbol: none == nil ? "book.closed" : "rectangle.split.2x1") {
            if let none { Button(none) { use(nil) }; Divider() }
            ForEach(shelf) { b in Button(b.name) { use(b.id) } }
            Divider(); Button("Get from website…") { site.open() }; Button("Open a file…") { Task { await bible.choose() } }
            if let current, let from = current.site { Divider(); Button("Check for changes on \(URL(string: from)?.host ?? "the website")…") { site.check(current) } }
            Menu("Remove") { ForEach(shelf) { b in Button("\(b.name)…") { removing = b } } }
        }
    }

    // MARK: Left side
    private var finder: some View {
        VStack(spacing: 0) {
            VStack(spacing: DS.Space.m) {
                TextField("John 3:16, or words", text: $bible.query).dsField().focused($typing).onSubmit { if bible.slides.isEmpty, let s = bible.suggestions.first { bible.pick(book: s) } }.overlay(alignment: .trailing) { if !bible.query.isEmpty { IconButton("xmark.circle.fill", "Clear", tint: DS.ink3, size: 26) { bible.query = ""; typing = true }.padding(.trailing, 2) } }
                HStack(spacing: DS.Space.s) { menu(bible.first?.info, nil) { id in Task { await bible.use(first: id) } }; if shelf.count > 1 { menu(bible.second?.info, "One language") { id in Task { await bible.use(second: id) } }.help("A second text on the same slides") }; Spacer(minLength: 0) }
            }.padding(DS.Space.l)
            Hairline()
            if let n = bible.note { Label(n, systemImage: "info.circle").font(DS.small).foregroundStyle(DS.ink3).lineLimit(2).frame(maxWidth: .infinity, alignment: .leading).padding([.horizontal, .top], DS.Space.l) }
            if let p = bible.problem { Text(p).font(DS.small).foregroundStyle(DS.warn).frame(maxWidth: .infinity, alignment: .leading).padding(DS.Space.l) }
            ScrollView {
                VStack(alignment: .leading, spacing: DS.Space.l) {
                    if !bible.suggestions.isEmpty { VStack(spacing: 2) { ForEach(bible.suggestions, id: \.self) { c in Button { bible.pick(book: c) } label: { Label(bible.first?.bible.book(c)?.name ?? c, systemImage: "book").dsRow() }.buttonStyle(.plain) } } }
                    if let b = bible.book {
                        SectionLabel(b.name)
                        LazyVGrid(columns: [GridItem(.adaptive(minimum: 38), spacing: DS.Space.xs)], spacing: DS.Space.xs) { ForEach(1...max(1, b.chapters.count), id: \.self) { n in Button { bible.pick(chapter: n) } label: { Text("\(n)").font(DS.small).monospacedDigit().frame(maxWidth: .infinity, minHeight: 30).background(DS.raised, in: .rect(cornerRadius: DS.Radius.s)).contentShape(.rect) }.buttonStyle(.plain).accessibilityLabel("Chapter \(n)") } }
                    }
                    if !bible.hits.isEmpty {
                        SectionLabel(bible.total > bible.hits.count ? "First \(bible.hits.count) of \(bible.total.formatted()) verses" : plural(bible.total, "verse"))
                        LazyVStack(spacing: 2) {
                            ForEach(bible.hits) { h in
                                Button { bible.pick(h) } label: {
                                    VStack(alignment: .leading, spacing: 3) { Text("\(bible.first?.bible.book(h.book)?.name ?? h.book) \(h.address.chapter):\(h.address.verse)").font(DS.small).foregroundStyle(DS.ink3); Text(h.text).font(DS.small).lineLimit(3).multilineTextAlignment(.leading) }.padding(.vertical, DS.Space.s).dsRow(selected: bible.isPicked(h))
                                }.buttonStyle(.plain)
                            }
                        }
                    } else if let c = bible.chapter {
                        SectionLabel(c.title).help("Click a verse to show only it, ⇧-click to take all up to it")
                        LazyVStack(spacing: 2) {
                            ForEach(c.verses, id: \.number) { v in
                                Button { bible.pick(verse: v.number, upTo: NSEvent.modifierFlags.contains(.shift)) } label: {
                                    HStack(alignment: .firstTextBaseline, spacing: DS.Space.m) { Text(v.label).foregroundStyle(DS.ink3).monospacedDigit().frame(minWidth: 18, alignment: .trailing); Text(v.text).lineLimit(3).multilineTextAlignment(.leading) }.font(DS.small).padding(.vertical, DS.Space.xs).dsRow(selected: c.chosen.contains(v.number))
                                }.buttonStyle(.plain).accessibilityAddTraits(c.chosen.contains(v.number) ? .isSelected : [])
                            }
                        }
                    } else if bible.query.isEmpty, !model.options.recentPassages.isEmpty {
                        VStack(spacing: 2) { SectionLabel("Recent").padding(.bottom, DS.Space.xs); ForEach(model.options.recentPassages, id: \.self) { r in Button { bible.query = r } label: { Label(r, systemImage: "clock").lineLimit(1).dsRow() }.buttonStyle(.plain) } }
                    } else if !bible.query.isEmpty, bible.slides.isEmpty, bible.suggestions.isEmpty, bible.book == nil { Text("Nothing found").font(DS.small).foregroundStyle(DS.ink3) }
                }.padding(DS.Space.l)
            }
        }
    }

    // MARK: Right side
    @ViewBuilder private var result: some View {
        if bible.slides.isEmpty {
            if !bible.hits.isEmpty { EmptyState("text.quote", "Choose a verse", hint: "Its slides appear here.") }
            else if bible.book != nil { EmptyState("text.quote", "Choose a chapter", hint: "Or go on typing: a chapter, a colon and the verses.") }
            else { EmptyState("text.quote", "Type a reference", hint: "“John 3:16-18”, “1 Кор 13:4-7”, or a few words from the verse.") }
        } else {
            let now = bible.liveIndex(live)
            VStack(spacing: 0) {
                PanelHeader(bible.heading, detail: plural(bible.slides.count, "slide")) {
                    IconButton("plus", "Add the next verse") { bible.extend() }.disabled(bible.following == nil)
                    IconButton("slider.horizontal.3", "Slide options", active: showsOptions) { showsOptions.toggle() }.popover(isPresented: $showsOptions, arrowEdge: .bottom) { ScriptureChoices(model: model, bible: bible) }
                }
                ScrollViewReader { r in
                    ScrollView { SlideGrid(slides: bible.slides, minimum: 220, selected: bible.selected, live: now, tap: { typing = false; bible.show($0) }) { i in Text(bible.titles.indices.contains(i) ? bible.titles[i] : "").foregroundStyle(DS.ink2) }.padding(DS.Space.l) }
                        .onChange(of: now) { _, n in if let n { withAnimation(DS.Motion.base) { r.scrollTo(n) } } }
                }
                Footer {
                    IconButton("chevron.left", "Previous slide") { bible.step(-1) }.disabled((now ?? 0) == 0)
                    IconButton("chevron.right", "Next slide") { bible.step(1) }.disabled(now == bible.slides.count - 1)
                    if let u = bible.saved { Text("Saved in “\(model.library)”").font(DS.small).foregroundStyle(DS.ink3); Button("Open") { model.openInShow(u) }.buttonStyle(.ds()) }
                    Spacer()
                    if bible.saved == nil { Button("Save as presentation") { bible.save() }.buttonStyle(.ds(.outline)).help("Adds the slides to the library “\(model.library)”") }
                    if now == nil { Button("Show") { bible.show(bible.selected ?? 0) }.buttonStyle(.ds(.primary)).keyboardShortcut(.return, modifiers: .command).help("Show the chosen slide (⌘↩)") } else { Button("Clear") { model.context.commands.run(.clear(.slide)) }.buttonStyle(.ds(.outline)).help("Take the slide off the screens") }
                }
            }
        }
    }
}
struct ScriptureChoices: View {
    @ObservedObject var model: InterchangeModel
    @ObservedObject var bible: BibleModel
    var body: some View {
        let o = bible.options
        VStack(spacing: DS.Space.s) {
            Field("Verses per slide") { Counter("Verses per slide", bible.bind(\.versesPerSlide), in: 1...12) }
            Field("Divide verses longer than") { Counter("Divide long verses", bible.bind(\.longest), in: 0...1000, step: 20) { $0 == 0 ? "Never" : "\($0) letters" } }
            Toggle("Verse numbers", isOn: bible.bind(\.numbers)).toggleStyle(.ds).frame(minHeight: DS.Height.control)
            if o.versesPerSlide > 1 { Toggle("Each verse on a new line", isOn: bible.bind(\.newLines)).toggleStyle(.ds).frame(minHeight: DS.Height.control) }
            Hairline().padding(.vertical, DS.Space.xs)
            Field("Reference") { DropMenu(o.reference.title) { ForEach(ScriptureOptions.Reference.allCases, id: \.self) { r in Button(r.title) { bible.options.reference = r } } }.fixedSize() }
            if o.reference != .none { Toggle("Name of the translation", isOn: bible.bind(\.addsTranslation)).toggleStyle(.ds).frame(minHeight: DS.Height.control) }
            Hairline().padding(.vertical, DS.Space.xs)
            Field("Style") { ThemeMenu(model: model, choice: bible.bind(\.theme)).fixedSize() }
            if bible.second != nil { Field("Two texts") { Segments(bible.bind(\.sideBySide), [.init(false, "One above other"), .init(true, "Side by side")]) } }
            Field("Text boxes") { HStack(spacing: DS.Space.s) { TextField("First", text: bible.bind(\.firstBox)).dsField(); if bible.second != nil { TextField("Second", text: bible.bind(\.secondBox)).dsField() } }.frame(width: 200) }.help("A theme styles boxes by these names")
        }.padding(DS.Space.l).frame(width: 400).background(DS.panel).foregroundStyle(DS.ink).font(DS.body).preferredColorScheme(.dark)
    }
}
