import SwiftUI
import Core
import Render
import ProFormat

/// Main mode “Bible”. The fields stand over the lists they lead through: book, chapter, verse.
struct BiblePage: View {
    @ObservedObject var model: InterchangeModel
    @ObservedObject var bible: BibleModel
    @ObservedObject var fields: BibleFields
    @ObservedObject var site: SiteModel
    @State private var hovering = false
    @State private var removing: BibleInfo?
    @State private var showsOptions = false
    @State private var size = CGSize(width: 1200, height: 760)
    init(_ m: InterchangeModel) { model = m; bible = m.bible; fields = m.bible.fields; site = m.bible.site }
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
            .task { fields.focus(fields.isSearching ? .words : .book); await bible.start(); await model.loadThemes() }
            .confirmationDialog("Remove “\(removing?.name ?? "")”?", isPresented: Binding { removing != nil } set: { if !$0 { removing = nil } }) { Button("Remove", role: .destructive) { if let r = removing { Task { await bible.remove(r) } } }; Button("Cancel", role: .cancel) {} } message: { Text("The text goes to the Trash. Presentations made from it stay.") }
    }
    private var page: some View {
        VStack(spacing: 0) {
            header; Hairline()
            HStack(spacing: 0) {
                BookColumn(bible: bible, fields: fields).frame(width: Self.books)
                Hairline(vertical: true)
                ChapterColumn(bible: bible).frame(width: Self.chapters)
                Hairline(vertical: true)
                VStack(spacing: 0) {
                    Group { if fields.isSearching { HitList(bible: bible, words: bible.words, query: fields.texts[.words] ?? "") } else { VerseColumn(bible: bible) } }.frame(maxWidth: .infinity, maxHeight: .infinity)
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
                }.disabled(fields.trouble != nil || bible.verses.isEmpty).frame(height: 36)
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
    private func field(_ e: BibleFields.Entry, _ name: String) -> some View {
        VStack(alignment: .leading, spacing: DS.Space.xs) {
            Text(name).font(DS.caption).foregroundStyle(DS.ink3).padding(.leading, DS.Space.xs).accessibilityHidden(true)
            box(e, name, "").help(e == .book ? "The name in any language. Armenian in Latin letters too: Saxmos or Saghmos" : name)
        }
    }
    private func box(_ e: BibleFields.Entry, _ name: String, _ placeholder: String) -> some View {
        let wrong = fields.trouble?.entry == e
        return PlaceField(fields: fields, entry: e, text: fields.texts[e] ?? "", label: name, placeholder: placeholder, size: e == .words ? 13 : 16)
            .padding(.horizontal, DS.Space.m).frame(height: 36).background(DS.well, in: .rect(cornerRadius: DS.Radius.s, style: .continuous))
            .overlay { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(wrong ? DS.warn : fields.entry == e ? DS.line3 : DS.line).allowsHitTesting(false) }
    }
    private var words: some View {
        VStack(alignment: .leading, spacing: DS.Space.xs) {
            HStack(spacing: DS.Space.s) { Text("Words in the text").font(DS.caption).foregroundStyle(DS.ink3).padding(.leading, DS.Space.xs); Spacer(minLength: 0) }.accessibilityHidden(true)
            HStack(spacing: 0) {
                box(.words, "Words in the text", "Find (⌘F)").overlay(alignment: .trailing) { if fields.isSearching { IconButton("xmark.circle.fill", "Close the results (Esc)", tint: DS.ink3, size: 26) { _ = fields.press(#selector(NSResponder.cancelOperation(_:)), in: .words) }.padding(.trailing, 4) } }
                IconButton("slider.horizontal.3", "Slide options", active: showsOptions) { showsOptions.toggle() }.popover(isPresented: $showsOptions, arrowEdge: .bottom) { ScriptureChoices(model: model, bible: bible) { showsOptions = false; DispatchQueue.main.async { bible.editsLook = true } } }.padding(.leading, DS.Space.s)
                more
            }
        }
    }
    @ViewBuilder private var note: some View {
        if let t = fields.trouble { Text(t.text).font(DS.small).foregroundStyle(DS.warn).lineLimit(2) }
        else if let h = fields.hint { Button { fields.useHint() } label: { HStack(spacing: DS.Space.s) { Text(h.text).lineLimit(2).multilineTextAlignment(.leading); Text("Go there").foregroundStyle(DS.ink).underline() }.font(DS.small).foregroundStyle(DS.ink3) }.buttonStyle(.plain).help("Open that psalm (⌥↩)") }
        else if let p = bible.problem { Text(p).font(DS.small).foregroundStyle(DS.warn).lineLimit(2) }
        else if let n = bible.copied { HStack(spacing: DS.Space.s) { Text("Copied \(plural(n, "slide")). Paste into a song with ⌘V").foregroundStyle(DS.ink3).lineLimit(2); Button("To songs") { model.context.ui.mode = "show" }.buttonStyle(.plain).underline().fixedSize() }.font(DS.small) }
        else if let u = bible.saved { HStack(spacing: DS.Space.s) { Text("Saved in “\(model.library)”").foregroundStyle(DS.ink3); Button("Open") { model.openInShow(u) }.buttonStyle(.plain).underline() }.font(DS.small) }
    }
    private var more: some View {
        IconMenu("ellipsis", "More") {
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
