import SwiftUI
import Core
import Render
import ProFormat

/// Main mode “Bible”. The fields stand over the lists they lead through: book, chapter, verse.
struct BiblePage: View {
    @ObservedObject var model: InterchangeModel
    @ObservedObject var bible: BibleModel
    @ObservedObject var site: SiteModel
    @State private var hovering = false
    @State private var removing: BibleInfo?
    @State private var showsOptions = false
    @State private var size = CGSize(width: 1200, height: 760)
    init(_ m: InterchangeModel) { model = m; bible = m.bible; site = m.bible.site }
    private var shelf: [BibleInfo] { model.shelf.list.items }

    var body: some View {
        Group {
            if site.isOpen { BibleSitePage(model: model, site: site) } else if shelf.isEmpty {
                EmptyState("book.closed", bible.isAdding ? "Reading the text" : "No Bible yet", hint: bible.problem ?? "Take the text from your website, or open a file: ProPresenter module, USFM, OSIS, Zefania XML or .spb.") {
                    Button("Get from website") { site.open() }.buttonStyle(.ds(.primary)).disabled(bible.isAdding)
                    Button("Open a file…") { Task { await bible.choose() } }.buttonStyle(.ds(.outline)).disabled(bible.isAdding)
                }
            } else { page }
        }.takesFiles($hovering) { u in Task { await bible.add(u) } }
            .task { bible.focus(bible.isSearching ? .words : .book); await bible.start(); await model.loadThemes() }
            .confirmationDialog("Remove “\(removing?.name ?? "")”?", isPresented: Binding { removing != nil } set: { if !$0 { removing = nil } }) { Button("Remove", role: .destructive) { if let r = removing { Task { await bible.remove(r) } } }; Button("Cancel", role: .cancel) {} } message: { Text("The text goes to the Trash. Presentations made from it stay.") }
    }
    private var page: some View {
        VStack(spacing: 0) {
            header; Hairline()
            HStack(spacing: 0) {
                BookColumn(bible: bible).frame(width: Self.books)
                Hairline(vertical: true)
                ChapterColumn(bible: bible).frame(width: Self.chapters)
                Hairline(vertical: true)
                VStack(spacing: 0) {
                    Group { if bible.isSearching { HitList(bible: bible) } else { VerseColumn(bible: bible) } }.frame(maxWidth: .infinity, maxHeight: .infinity)
                    if bible.picks != nil { Hairline(); PickTray(bible: bible) }
                }
                Hairline(vertical: true)
                AirColumn(model: model, bible: bible).frame(width: Self.side).frame(maxHeight: .infinity).background { Blank(bible: bible) }
            }
        }.background { GeometryReader { g in Color.clear.onChange(of: g.size, initial: true) { _, s in size = s } } }
            .sheet(isPresented: $bible.editsLook) { BibleLookSheet(bible, fitting: size) }.onDisappear { bible.editsLook = false }
    }
    static let books = 220.0, chapters = 92.0, side = 300.0

    // MARK: Fields
    private var header: some View {
        HStack(alignment: .bottom, spacing: 0) {
            field(.book, "Book").padding(.leading, DS.Space.m).padding(.trailing, DS.Space.s).frame(width: Self.books)
            field(.chapter, "Chapter").padding(.horizontal, DS.Space.s).frame(width: Self.chapters)
            HStack(alignment: .bottom, spacing: DS.Space.m) {
                field(.verse, "Verse").frame(width: 92)
                Group {
                    if bible.picks == nil { Button("Show") { bible.show() }.buttonStyle(.ds(.primary)).help("Put the chosen verse on the screen (↩)") }
                    else { Button(bible.isPicked ? "Remove" : "Add") { bible.pick() }.buttonStyle(.ds(.outline)).help(bible.isPicked ? "Take this verse out of the gathered ones (↩)" : "Add this verse to the ones to copy (↩)") }
                }.disabled(bible.trouble != nil || bible.verses.isEmpty).frame(height: 36)
                HStack(spacing: 0) {
                    IconButton("chevron.up", "Previous verse (↑)") { bible.go(-1) }; IconButton("chevron.down", "Next verse (↓)") { bible.go(1) }
                }.frame(height: 36)
                Button { bible.gather(bible.picks == nil) } label: { Label(bible.picks == nil ? "Select" : "Cancel", systemImage: bible.picks == nil ? "checkmark.circle" : "xmark") }.buttonStyle(.ds(.outline)).disabled(bible.verses.isEmpty)
                    .help(bible.picks == nil ? "Choose several places and copy them as slides (⇧⌘A). ⌘-click a verse does the same" : "Stop choosing (Esc, or a click on an empty place)").frame(height: 36)
                HStack(spacing: 0) { note; Spacer(minLength: 0) }.frame(minHeight: 36)
            }.padding(.leading, DS.Space.s).padding(.trailing, DS.Space.m)
            words.padding(.horizontal, DS.Space.m).frame(width: Self.side)
        }.padding(.top, DS.Space.m).padding(.bottom, DS.Space.m).background { Blank(bible: bible) }
    }
    private func field(_ e: BibleModel.Entry, _ name: String) -> some View {
        VStack(alignment: .leading, spacing: DS.Space.xs) {
            Text(name).font(DS.caption).foregroundStyle(DS.ink3).padding(.leading, DS.Space.xs).accessibilityHidden(true)
            box(e, name, "").help(e == .book ? "The name in any language. Armenian in Latin letters too: Saxmos or Saghmos" : name)
        }
    }
    private func box(_ e: BibleModel.Entry, _ name: String, _ placeholder: String) -> some View {
        let wrong = bible.trouble?.entry == e
        return EntryField(bible: bible, entry: e, text: bible.texts[e] ?? "", label: name, placeholder: placeholder, size: e == .words ? 13 : 16)
            .padding(.horizontal, DS.Space.m).frame(height: 36).background(DS.well, in: .rect(cornerRadius: DS.Radius.s, style: .continuous))
            .overlay { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(wrong ? DS.warn : bible.entry == e ? DS.line3 : DS.line).allowsHitTesting(false) }
    }
    private var words: some View {
        VStack(alignment: .leading, spacing: DS.Space.xs) {
            HStack(spacing: DS.Space.s) { Text("Words in the text").font(DS.caption).foregroundStyle(DS.ink3).padding(.leading, DS.Space.xs); Spacer(minLength: 0) }.accessibilityHidden(true)
            HStack(spacing: 0) {
                box(.words, "Words in the text", "Find (⌘F)").overlay(alignment: .trailing) { if bible.isSearching { IconButton("xmark.circle.fill", "Close the results (Esc)", tint: DS.ink3, size: 26) { _ = bible.press(#selector(NSResponder.cancelOperation(_:)), in: .words) }.padding(.trailing, 4) } }
                IconButton("slider.horizontal.3", "Slide options", active: showsOptions) { showsOptions.toggle() }.popover(isPresented: $showsOptions, arrowEdge: .bottom) { ScriptureChoices(model: model, bible: bible) { showsOptions = false; DispatchQueue.main.async { bible.editsLook = true } } }.padding(.leading, DS.Space.s)
                more
            }
        }
    }
    @ViewBuilder private var note: some View {
        if let t = bible.trouble { Text(t.text).font(DS.small).foregroundStyle(DS.warn).lineLimit(2) }
        else if let h = bible.hint { Button { bible.useHint() } label: { HStack(spacing: DS.Space.s) { Text(h.text).lineLimit(2).multilineTextAlignment(.leading); Text("Go there").foregroundStyle(DS.ink).underline() }.font(DS.small).foregroundStyle(DS.ink3) }.buttonStyle(.plain).help("Open that psalm (⌥↩)") }
        else if let p = bible.problem { Text(p).font(DS.small).foregroundStyle(DS.warn).lineLimit(2) }
        else if let n = bible.copied { HStack(spacing: DS.Space.s) { Text("Copied \(plural(n, "slide")). Paste into a song with ⌘V").foregroundStyle(DS.ink3).lineLimit(2); Button("To songs") { model.context.ui.mode = "show" }.buttonStyle(.plain).underline().fixedSize() }.font(DS.small) }
        else if let u = bible.saved { HStack(spacing: DS.Space.s) { Text("Saved in “\(model.library)”").foregroundStyle(DS.ink3); Button("Open") { model.openInShow(u) }.buttonStyle(.plain).underline() }.font(DS.small) }
    }
    private var more: some View {
        MoreMenu {
            Button("Save \(bible.title(bible.spot)) as presentation") { bible.save() }; Button("Copy \(bible.title(bible.spot))") { bible.gather(false); bible.copy() }
            Button("Select several places") { bible.gather(true) }.disabled(bible.picks != nil)
            Button("Change the look…") { bible.editsLook = true }
            Divider()
            Picker("Text", selection: Binding { bible.first?.info.id } set: { id in Task { await bible.use(first: id) } }) { ForEach(shelf) { b in Text(b.name).tag(Optional(b.id)) } }
            if shelf.count > 1 { Picker("Second text on the slides", selection: Binding { bible.second?.info.id } set: { id in Task { await bible.use(second: id) } }) { Text("None").tag(UUID?.none); ForEach(shelf.filter { $0.id != bible.first?.info.id }) { b in Text(b.name).tag(Optional(b.id)) } } }
            Divider(); Button("Get another text from a website…") { site.open() }; Button("Open a file…") { Task { await bible.choose() } }
            if let i = bible.first?.info, let from = i.site { Button("Check for changes on \(URL(string: from)?.host ?? "the website")…") { site.check(i) } }
            Menu("Remove") { ForEach(shelf) { b in Button("\(b.name)…") { removing = b } } }
        }
    }
}

// MARK: Lists
/// Whatever has nothing on it: a click there ends gathering.
private struct Blank: View {
    let bible: BibleModel
    var body: some View { Color.clear.contentShape(.rect).onTapGesture { bible.gather(false) }.accessibilityHidden(true) }
}
/// Scrolls, and what its rows leave free is an empty place too.
private struct Roll<Content: View>: View {
    let bible: BibleModel
    @ViewBuilder let content: () -> Content
    var body: some View { GeometryReader { g in ScrollView { content().frame(maxWidth: .infinity, minHeight: max(0, g.size.height.rounded(.down) - 1), alignment: .top).background { Blank(bible: bible) } } } }
}
/// A list that moves only to bring a chosen row into sight, and leaves alone what is there already.
private struct Rows<ID: Hashable, Content: View>: View {
    let bible: BibleModel, start: ID?
    @ViewBuilder let content: (ScrollViewProxy, Sight<ID>) -> Content
    @State private var sight = Sight<ID>()
    var body: some View {
        ScrollViewReader { r in Roll(bible: bible) { content(r, sight) }.onAppear { if let start { r.scrollTo(start, anchor: .center) } } }
    }
}
/// The rows that are drawn now: those in sight and hardly any more.
private final class Sight<ID: Hashable> {
    var rows: Set<ID> = []
    /// A row half hidden at the edge comes in by itself, one from far away with its surroundings.
    @MainActor func reveal(_ id: ID, _ r: ScrollViewProxy) { r.scrollTo(id, anchor: rows.contains(id) ? nil : .center) }
}
private extension View {
    func seen<ID: Hashable>(_ id: ID, by s: Sight<ID>) -> some View { onAppear { s.rows.insert(id) }.onDisappear { s.rows.remove(id) } }
}
private struct AirDot: View { var body: some View { Circle().fill(DS.live).frame(width: 7, height: 7).accessibilityLabel("On the screen") } }

private struct BookColumn: View {
    @ObservedObject var bible: BibleModel
    var body: some View {
        let all = bible.first?.bible.books ?? [], names = Dictionary(all.map { ($0.code, $0.name) }, uniquingKeysWith: { a, _ in a })
        let list = bible.matches ?? all.map { .init(code: $0.code, said: nil) }
        Rows(bible: bible, start: bible.spot.book) { r, sight in
            LazyVStack(spacing: 0) {
                if list.isEmpty { Text(bible.first == nil ? "Reading the text" : "↩ looks for these words in the text").font(DS.small).foregroundStyle(DS.ink3).frame(maxWidth: .infinity, alignment: .leading).padding(DS.Space.m) }
                ForEach(list) { m in
                    Button { bible.click(book: m.code) } label: {
                        HStack(spacing: DS.Space.s) {
                            Text(names[m.code] ?? m.code).lineLimit(1); Spacer(minLength: 0)
                            if let s = m.said { Text(s).font(DS.caption).foregroundStyle(DS.ink4).lineLimit(1) }
                            if bible.air?.spot.book == m.code { AirDot() }
                        }.dsRow(selected: m.code == bible.spot.book)
                    }.buttonStyle(.plain).seen(m.code, by: sight).accessibilityAddTraits(m.code == bible.spot.book ? .isSelected : [])
                }
            }.padding(DS.Space.s)
                .onChange(of: bible.spot.book) { _, b in if bible.stays != bible.spot { sight.reveal(b, r) } }.onChange(of: bible.matches == nil) { r.scrollTo(bible.spot.book, anchor: .center) }
        }.accessibilityLabel("Books")
    }
}
private struct ChapterColumn: View {
    @ObservedObject var bible: BibleModel
    var body: some View {
        let k = bible.book, air = bible.air?.spot.book == bible.spot.book ? bible.air?.spot.chapter : nil
        Rows(bible: bible, start: bible.spot.chapter) { r, _ in
            LazyVStack(spacing: 0) {
                ForEach(1..<((k?.chapters.count ?? 0) + 1), id: \.self) { n in
                    Button { bible.choose(chapter: n) } label: {
                        HStack(spacing: DS.Space.s) { Text("\(n)").monospacedDigit(); Spacer(minLength: 0); if air == n { AirDot() } }.padding(.leading, DS.Space.s).dsRow(selected: n == bible.spot.chapter)
                    }.buttonStyle(.plain).disabled(k?.chapter(n).isEmpty != false).accessibilityLabel("Chapter \(n)").accessibilityAddTraits(n == bible.spot.chapter ? .isSelected : [])
                }
            }.padding(DS.Space.s).onChange(of: bible.spot.chapter) { _, n in r.scrollTo(n) }
        }.id(bible.spot.book).accessibilityLabel("Chapters")
    }
}
private struct VerseColumn: View {
    @ObservedObject var bible: BibleModel
    var body: some View {
        let s = bible.spot, air = bible.air.flatMap { $0.spot.book == s.book && $0.spot.chapter == s.chapter ? $0 : nil }
        let gathers = bible.picks != nil, picked = bible.picked
        Rows(bible: bible, start: s.verses.lowerBound > 1 ? s.verses.lowerBound : nil) { r, sight in
            LazyVStack(spacing: 0) {
                ForEach(bible.verses, id: \.number) { v in
                    let on = air?.spot.verses.contains(v.number) == true
                    VerseRow(verse: v, isChosen: s.verses.contains(v.number), isOnAir: on, part: on && (air?.parts ?? 1) > 1 ? "\(air!.part) of \(air!.parts)" : nil, isPicked: gathers ? picked.contains { $0.contains(v.number) } : nil).equatable()
                        .gesture(TapGesture(count: 2).onEnded { if bible.showsOnDoubleClick { bible.show() } }).simultaneousGesture(TapGesture().onEnded { bible.click(verse: v.number, NSEvent.modifierFlags) })
                        .contextMenu {
                            Button("Show on the screen") { bible.choose(verse: v.number); bible.show() }
                            Button("Take all up to this verse") { bible.choose(verse: v.number, upTo: true) }
                            Button(bible.picks?.isEmpty == false ? "Copy the gathered places" : "Copy") { if bible.picks?.isEmpty != false, !s.verses.contains(v.number) { bible.choose(verse: v.number) }; bible.copy() }
                            if !gathers { Button("Select several") { bible.gather(true); bible.choose(verse: v.number); bible.pick() } }
                        }.seen(v.number, by: sight).accessibilityAction { bible.choose(verse: v.number); if gathers { bible.pick() } else { bible.show() } }
                }
            }.padding(DS.Space.m).onChange(of: s.verses) { old, n in
                // The end that moved: with Shift it may be the last verse.
                let end = old.lowerBound == n.lowerBound ? n.upperBound : n.lowerBound
                if bible.stays != bible.spot, let v = bible.verses.last(where: { $0.number <= end }) { sight.reveal(v.number, r) }
            }
        }.id("\(s.book) \(s.chapter)").accessibilityLabel("Verses")
    }
}
private struct VerseRow: View, Equatable {
    let verse: Bible.Verse, isChosen: Bool, isOnAir: Bool, part: String?
    /// Among the gathered places. Nil: none are being gathered.
    var isPicked: Bool?
    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: DS.Space.l) {
            // The mark and the part have places of their own, so the lines of the text never break anew and nothing below moves.
            Text(verse.label).font(DS.small).monospacedDigit().foregroundStyle(isOnAir ? DS.live : isChosen ? DS.ink : DS.ink3).padding(.leading, 18).frame(minWidth: 42, alignment: .trailing)
                .overlay(alignment: .leading) { if let isPicked { Tick(isPicked).offset(x: -2) } }
                .overlay(alignment: .topTrailing) { if let part { Text(part).font(DS.caption).monospacedDigit().foregroundStyle(DS.live).fixedSize().offset(y: 19) } }
            Text(verse.text).font(DS.text(15)).lineSpacing(3).foregroundStyle(isChosen || isOnAir ? DS.ink : DS.ink2).frame(maxWidth: .infinity, alignment: .leading)
        }.padding(.vertical, DS.Space.m).padding(.horizontal, DS.Space.m).background(isChosen ? DS.selected : .clear, in: .rect(cornerRadius: DS.Radius.s, style: .continuous))
            .overlay(alignment: .leading) { if isOnAir { Capsule().fill(DS.live).frame(width: 3).padding(.vertical, DS.Space.s) } }.padding(.vertical, 1).contentShape(.rect)
            .accessibilityElement(children: .ignore).accessibilityLabel("\(verse.label). \(verse.text)").accessibilityValue([isPicked == true ? "Gathered" : "", isOnAir ? "On the screen" : ""].filter { !$0.isEmpty }.joined(separator: ", ")).accessibilityAddTraits(isChosen ? [.isButton, .isSelected] : .isButton)
    }
}
private struct Tick: View {
    let on: Bool
    init(_ on: Bool) { self.on = on }
    var body: some View { Image(systemName: on ? "checkmark.circle.fill" : "circle").font(.system(size: 16)).foregroundStyle(on ? DS.ink : DS.ink4).accessibilityHidden(true) }
}
/// The gathered places, ready to be copied.
private struct PickTray: View {
    @ObservedObject var bible: BibleModel
    var body: some View {
        let list = bible.picks ?? []
        HStack(spacing: DS.Space.m) {
            if list.isEmpty { Text("Click verses, or type a place and press ↩. A click on an empty place ends it.").font(DS.small).foregroundStyle(DS.ink3).lineLimit(2).frame(maxWidth: .infinity, alignment: .leading) } else {
                ScrollViewReader { r in
                    ScrollView(.horizontal, showsIndicators: false) {
                        HStack(spacing: DS.Space.s) {
                            ForEach(Array(list.enumerated()), id: \.offset) { i, s in
                                HStack(spacing: 2) {
                                    Button(bible.title(s)) { bible.open(bible.title(s)) }.buttonStyle(.plain).font(DS.small).lineLimit(1).fixedSize().help("Go there")
                                    IconButton("xmark", "Remove \(bible.title(s))", tint: DS.ink3, size: 22) { bible.unpick(s) }
                                }.padding(.leading, DS.Space.m).padding(.trailing, 3).frame(height: 30).background(DS.raised, in: .capsule).id(i)
                            }
                        }
                    }.onChange(of: list.count) { r.scrollTo(list.count - 1) }
                }
                Button("Clear") { bible.gather(false) }.buttonStyle(.ds(.outline)).help("Forget these places")
            }
            Button { bible.copy() } label: { Label("Copy", systemImage: "doc.on.doc") }.buttonStyle(.ds(.primary)).disabled(list.isEmpty).help("Copy as slides in the look of the Bible (⌘C)")
        }.padding(.horizontal, DS.Space.l).frame(height: 56).accessibilityElement(children: .contain).accessibilityLabel("Gathered places")
    }
}
private struct HitList: View {
    @ObservedObject var bible: BibleModel
    var body: some View {
        let query = bible.texts[.words] ?? ""
        VStack(spacing: 0) {
            HStack(spacing: DS.Space.m) {
                Text(bible.total == 0 ? "Nothing found" : bible.total > bible.hits.count ? "First \(bible.hits.count) of \(bible.total.formatted()) verses" : plural(bible.total, "verse")).font(DS.small).foregroundStyle(DS.ink3).monospacedDigit()
                Spacer(minLength: 0)
                Segments($bible.searchesBook, [.init(false, "Whole Bible"), .init(true, bible.book?.name ?? "This book")])
            }.padding(.horizontal, DS.Space.l).frame(height: 44)
            Hairline()
            ScrollViewReader { r in
                Roll(bible: bible) {
                    LazyVStack(spacing: 0) {
                        ForEach(Array(bible.hits.enumerated()), id: \.element.id) { i, h in
                            let on = bible.air?.spot.book == h.book && bible.air?.spot.chapter == h.address.chapter && bible.air?.spot.verses.contains(h.address.verse) == true
                            VStack(alignment: .leading, spacing: 4) {
                                HStack(spacing: DS.Space.s) { if let p = bible.picks { Tick(BibleModel.has(.init(book: h.book, chapter: h.address.chapter, verses: h.address.verse...h.address.verse), p)) }; Text("\(bible.first?.bible.book(h.book)?.name ?? h.book) \(h.address.chapter):\(h.address.verse)").font(DS.small).foregroundStyle(DS.ink); if on { AirDot() } }.frame(height: 18)
                                marked(h.text, query).font(DS.text(14)).lineSpacing(2)
                            }.frame(maxWidth: .infinity, alignment: .leading).padding(DS.Space.m).background(i == bible.hit ? DS.selected : .clear, in: .rect(cornerRadius: DS.Radius.s, style: .continuous)).padding(.vertical, 1).contentShape(.rect)
                                .gesture(TapGesture(count: 2).onEnded { if bible.showsOnDoubleClick { bible.show(h) } }).simultaneousGesture(TapGesture().onEnded { bible.click(h, NSEvent.modifierFlags) }).id(i)
                                .accessibilityElement(children: .combine).accessibilityAddTraits(i == bible.hit ? [.isButton, .isSelected] : .isButton).accessibilityAction { if bible.picks == nil { bible.show(h) } else { bible.pick(h); bible.pick() } }
                        }
                    }.padding(DS.Space.m)
                }.onChange(of: bible.hit) { _, i in if bible.stays != bible.spot { r.scrollTo(i) } }.onChange(of: bible.hits) { r.scrollTo(0, anchor: .top) }
            }
        }
    }
    private func marked(_ text: String, _ query: String) -> Text {
        var out = AttributedString()
        for (i, m) in BibleSearch.marks(text, query).enumerated() { var a = AttributedString((i == 0 ? "" : " ") + m.word); a.foregroundColor = m.found ? DS.ink : DS.ink3; out += a }
        return Text(out)
    }
}

// MARK: The screen
private struct AirColumn: View {
    @ObservedObject var model: InterchangeModel
    @ObservedObject var bible: BibleModel
    @ObservedObject var screens: Store<ScreenSpec>
    @StateObject private var audience: Part<Bool>
    @StateObject private var shows: Part<Bool>
    init(model m: InterchangeModel, bible: BibleModel) {
        model = m; self.bible = bible; screens = m.ws.screens; let live = m.context.live
        _audience = StateObject(wrappedValue: Part(live) { $0.audienceEnabled }); _shows = StateObject(wrappedValue: Part(live) { $0.slide != nil })
    }
    var body: some View {
        let recent = model.options.recentPassages
        VStack(spacing: 0) {
            VStack(alignment: .leading, spacing: DS.Space.m) {
                if let s = screens.items.first(where: { !$0.isStage }) {
                    OutputPreview(model.context, screenID: s.id).aspectRatio(s.size.width / max(s.size.height, 1), contentMode: .fit).clipShape(.rect(cornerRadius: DS.Radius.m, style: .continuous))
                        .overlay { RoundedRectangle(cornerRadius: DS.Radius.m, style: .continuous).strokeBorder(DS.line) }.accessibilityLabel("Preview of \(s.name)")
                }
                HStack(spacing: DS.Space.s) {
                    Circle().fill(shows.value && audience.value ? DS.live : DS.ink4).frame(width: 7, height: 7)
                    Text(bible.air.map { bible.title($0.spot) } ?? (shows.value ? "Another slide" : "Nothing on the screen")).foregroundStyle(shows.value ? DS.ink : DS.ink3).lineLimit(1)
                    if let a = bible.air, a.parts > 1 { Text("\(a.part) of \(a.parts)").font(DS.small).foregroundStyle(DS.ink3).monospacedDigit().fixedSize() }
                    Spacer(minLength: 0)
                    Button("Clear") { bible.clear() }.buttonStyle(.ds(.outline)).disabled(!shows.value).help("Take the words off the screen")
                }
                Button { bible.editsLook = true } label: { Label("Change the look…", systemImage: "textformat").frame(maxWidth: .infinity) }.buttonStyle(.ds(.outline)).help("Font, size, colour and place of the verse and of the reference")
                if !audience.value { HStack(spacing: DS.Space.s) { Text("People do not see it yet.").foregroundStyle(DS.ink3); Button("Turn on Audience") { model.context.live.audienceEnabled = true }.buttonStyle(.plain).underline().help("Turn the outputs for the audience on") }.font(DS.small) }
            }.padding(DS.Space.l)
            Hairline()
            PanelHeader("History") { if !recent.isEmpty { IconButton("trash", "Clear the history") { bible.forgetHistory() } } }
            if recent.isEmpty { EmptyState("clock", "Nothing shown yet", hint: "Type a book, ⇥ chapter, ⇥ verse, ↩ to the screen.") } else {
                Roll(bible: bible) {
                    LazyVStack(spacing: 0) {
                        ForEach(recent, id: \.self) { r in
                            Text(r).lineLimit(1).dsRow(selected: r == bible.title(bible.spot)).gesture(TapGesture(count: 2).onEnded { if bible.showsOnDoubleClick, bible.open(r) { bible.show() } }).simultaneousGesture(TapGesture().onEnded { if bible.open(r) { bible.pick(NSEvent.modifierFlags); if !bible.isSearching { bible.focus(.verse) } } })
                                .help("Click to choose, double-click to show").accessibilityAddTraits(.isButton).accessibilityAction { if bible.open(r) { bible.show() } }
                        }
                    }.padding(.horizontal, DS.Space.s).padding(.bottom, DS.Space.s)
                }
            }
        }
    }
}

// MARK: Options
struct ScriptureChoices: View {
    @ObservedObject var model: InterchangeModel
    @ObservedObject var bible: BibleModel
    var changeLook: () -> Void = {}
    var body: some View {
        let o = bible.options, own = bible.look.isOwn
        VStack(spacing: DS.Space.s) {
            if let s = bible.sample { SlideThumbnail(s, width: 376).clipShape(.rect(cornerRadius: DS.Radius.m, style: .continuous)).overlay { RoundedRectangle(cornerRadius: DS.Radius.m, style: .continuous).strokeBorder(DS.line) }.padding(.bottom, DS.Space.xs).accessibilityLabel("How the chosen verse will look") }
            Field("Verses per slide") { Counter("Verses per slide", bible.bind(\.versesPerSlide), in: 1...12) }
            Field("Divide verses longer than") { Counter("Divide long verses", bible.bind(\.longest), in: 0...1000, step: 20) { $0 == 0 ? "Never" : "\($0) letters" } }
            Toggle("Verse numbers", isOn: bible.bind(\.numbers)).toggleStyle(.ds).frame(minHeight: DS.Height.control)
            Toggle("Each verse on a new line", isOn: bible.bind(\.newLines)).toggleStyle(.ds).frame(minHeight: DS.Height.control)
            Hairline().padding(.vertical, DS.Space.xs)
            if own { Toggle("Reference", isOn: Binding { o.reference != .none } set: { bible.options.reference = $0 ? .box : .none; bible.renew() }).toggleStyle(.ds).frame(minHeight: DS.Height.control) } else {
                Field("Reference") { DropMenu(o.reference.title) { ForEach(ScriptureOptions.Reference.allCases, id: \.self) { r in Button(r.title) { bible.options.reference = r } } }.fixedSize() }
            }
            if o.reference != .none { Toggle("Name of the translation", isOn: bible.bind(\.addsTranslation)).toggleStyle(.ds).frame(minHeight: DS.Height.control) }
            if bible.second != nil { Field("Two texts") { Segments(bible.bind(\.sideBySide), [.init(false, "One above other"), .init(true, "Side by side")]) } }
            Hairline().padding(.vertical, DS.Space.xs)
            Field("Look") { Button(own ? "Own look…" : "Style of the screen…") { changeLook() }.buttonStyle(.ds(.outline)).help("Font, size, colour and place of the verse and of the reference") }
            if !own {
                Field("Style") { ThemeMenu(model: model, choice: bible.bind(\.theme)).fixedSize() }
                Field("Text boxes") { HStack(spacing: DS.Space.s) { TextField("First", text: bible.bind(\.firstBox)).dsField(); if bible.second != nil { TextField("Second", text: bible.bind(\.secondBox)).dsField() } }.frame(width: 200) }.help("A theme styles boxes by these names")
            }
        }.padding(DS.Space.l).frame(width: 400).background(DS.panel).foregroundStyle(DS.ink).font(DS.body).preferredColorScheme(.dark)
    }
}
