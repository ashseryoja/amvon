import SwiftUI
import Core
import Render
import ProFormat

/// Whatever has nothing on it: a click there ends gathering.
struct Blank: View {
    let bible: BibleModel
    var body: some View { Color.clear.contentShape(.rect).onTapGesture { bible.gather(false) }.accessibilityHidden(true) }
}
/// Scrolls, and what its rows leave free is an empty place too.
struct Roll<Content: View>: View {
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
struct AirDot: View { var body: some View { Circle().fill(DS.live).frame(width: 7, height: 7).accessibilityLabel("On the screen") } }

struct BookColumn: View {
    @ObservedObject var bible: BibleModel
    @ObservedObject var fields: BibleFields
    var body: some View {
        let all = bible.first?.bible.books ?? [], names = Dictionary(all.map { ($0.code, $0.name) }, uniquingKeysWith: { a, _ in a })
        let list = fields.matches ?? all.map { .init(code: $0.code, said: nil) }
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
                .onChange(of: bible.spot.book) { _, b in if bible.stays != bible.spot { sight.reveal(b, r) } }.onChange(of: fields.matches == nil) { r.scrollTo(bible.spot.book, anchor: .center) }
        }.accessibilityLabel("Books")
    }
}
struct ChapterColumn: View {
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
struct VerseColumn: View {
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
struct PickTray: View {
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
/// Verses with the words that are looked for.
struct HitList: View {
    @ObservedObject var bible: BibleModel
    @ObservedObject var words: WordSearch
    let query: String
    var body: some View {
        VStack(spacing: 0) {
            HStack(spacing: DS.Space.m) {
                Text(count).font(DS.small).foregroundStyle(DS.ink3).monospacedDigit()
                Spacer(minLength: 0)
                Segments($bible.searchesBook, [.init(false, "Whole Bible"), .init(true, bible.book?.name ?? "This book")])
            }.padding(.horizontal, DS.Space.l).frame(height: 44)
            Hairline()
            ScrollViewReader { r in
                Roll(bible: bible) {
                    LazyVStack(spacing: 0) {
                        ForEach(Array(words.hits.enumerated()), id: \.element.id) { i, h in
                            let on = bible.air?.spot.book == h.book && bible.air?.spot.chapter == h.address.chapter && bible.air?.spot.verses.contains(h.address.verse) == true
                            VStack(alignment: .leading, spacing: 4) {
                                HStack(spacing: DS.Space.s) { if let p = bible.picks { Tick(p.has(BiblePlace(book: h.book, chapter: h.address.chapter, verses: h.address.verse...h.address.verse))) }; Text("\(bible.first?.bible.book(h.book)?.name ?? h.book) \(h.address.chapter):\(h.address.verse)").font(DS.small).foregroundStyle(DS.ink); if on { AirDot() } }.frame(height: 18)
                                marked(h.text).font(DS.text(14)).lineSpacing(2)
                            }.frame(maxWidth: .infinity, alignment: .leading).padding(DS.Space.m).background(i == words.chosen ? DS.selected : .clear, in: .rect(cornerRadius: DS.Radius.s, style: .continuous)).padding(.vertical, 1).contentShape(.rect)
                                .gesture(TapGesture(count: 2).onEnded { if bible.showsOnDoubleClick { bible.show(h) } }).simultaneousGesture(TapGesture().onEnded { bible.click(h, NSEvent.modifierFlags) }).id(i)
                                .accessibilityElement(children: .combine).accessibilityAddTraits(i == words.chosen ? [.isButton, .isSelected] : .isButton).accessibilityAction { bible.take(h) }
                        }
                    }.padding(DS.Space.m)
                }.onChange(of: words.chosen) { _, i in if bible.stays != bible.spot { r.scrollTo(i) } }.onChange(of: words.hits) { r.scrollTo(0, anchor: .top) }
            }
        }
    }
    private var count: String { words.total == 0 ? words.isRunning ? "Looking" : "Nothing found" : words.total > words.hits.count ? "First \(words.hits.count) of \(words.total.formatted()) verses" : plural(words.total, "verse") }
    private func marked(_ text: String) -> Text {
        var out = AttributedString()
        for (i, m) in BibleSearch.marks(text, query).enumerated() { var a = AttributedString((i == 0 ? "" : " ") + m.word); a.foregroundColor = m.found ? DS.ink : DS.ink3; out += a }
        return Text(out)
    }
}
