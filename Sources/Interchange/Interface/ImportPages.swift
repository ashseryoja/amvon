import SwiftUI
import Core
import ProFormat
import Render

/// The one window of this module besides the Bible: pages on the left, the current one on the right.
struct InterchangeWindow: View {
    @ObservedObject var model: InterchangeModel
    var body: some View {
        HStack(spacing: 0) {
            VStack(alignment: .leading, spacing: 2) {
                ForEach(InterchangeModel.Page.allCases) { p in
                    if p == .export { SectionLabel("Workspace").padding(.horizontal, DS.Space.m).padding(.top, DS.Space.xl).padding(.bottom, DS.Space.xs) }
                    if p == .proPresenter { SectionLabel("Bring in").padding(.horizontal, DS.Space.m).padding(.top, DS.Space.xs).padding(.bottom, DS.Space.xs) }
                    Button { model.page = p } label: { HStack(spacing: DS.Space.m) { Image(systemName: p.symbol).frame(width: 20); Text(p.title) }.dsRow(selected: model.page == p) }.buttonStyle(.plain).accessibilityAddTraits(model.page == p ? .isSelected : [])
                }
                Spacer()
            }.padding(DS.Space.l).frame(width: 216)
            Hairline(vertical: true)
            Group {
                switch model.page {
                case .proPresenter: SourcePage(model: model, source: model.source)
                case .text: TextPage(model: model)
                case .files: FilesPage(model: model)
                case .export: ExportPage(model: model)
                case .media: MediaPage(model: model, media: model.media)
                case .backups: BackupPage(model: model, keeper: model.backups)
                }
            }.id(model.page).frame(maxWidth: .infinity, maxHeight: .infinity)
        }.task { await model.loadThemes() }
    }
}

// MARK: From ProPresenter
@MainActor final class SourceModel: ObservableObject {
    @Published var source: ProPresenterSource? { didSet { if source != oldValue { inventory = nil } } }
    @Published private(set) var sources: [ProPresenterSource] = []
    @Published private(set) var inventory: ProPresenterSource.Inventory?
    @Published var options = ProPresenterOptions()
    @Published var problem: String?
    let model: InterchangeModel // both live as long as the app
    init(_ m: InterchangeModel) { model = m; options.usesLiveLook = true }
    func find() {
        guard sources.isEmpty else { return }
        sources = Launch.option("--source").map { ProPresenterSource.looksLikeWorkspace(URL(fileURLWithPath: $0)) ? [ProPresenterSource(root: URL(fileURLWithPath: $0))] : [] } ?? ProPresenterSource.discover()
        if source == nil { source = sources.first }
        read()
    }
    func choose() async {
        guard let u = await model.choose("Choose the workspace folder of ProPresenter: it holds Libraries and Configuration", folders: true, files: false).first else { return }
        let inside = [u] + ((try? FileManager.default.contentsOfDirectory(at: u, includingPropertiesForKeys: nil, options: .skipsHiddenFiles)) ?? [])
        guard let found = inside.first(where: ProPresenterSource.looksLikeWorkspace) else { problem = "“\(u.lastPathComponent)” holds no ProPresenter workspace."; return }
        problem = nil
        let s = ProPresenterSource(root: found); if !sources.contains(s) { sources.append(s) }
        source = s; read()
    }
    func read() {
        guard let s = source, inventory == nil else { return }
        model.job(.proPresenter).run("Reading the workspace") { [weak self] j in
            let i = try? await offMain { s.inventory(progress: j.reporter) }
            if let self, self.source == s, let i { self.inventory = i; self.options.libraries = Set(i.libraries.map(\.name)); if Launch.runs { DispatchQueue.main.async { self.start() } } }
            return nil
        }
    }
    func start() {
        guard let s = source, let i = inventory else { return }
        var o = options; if o.libraries?.isEmpty == true { o.categories.remove(.libraries) }
        model.job(.proPresenter).run("Copying") { [self] j in
            let c = model.context, importer = ProPresenterImporter(s, options: o, workspace: c.workspace, documents: c.documents) { j.show($0) }
            var r = await importer.run(i)
            if o.usesLiveLook, let id = importer.liveLook {
                let nothingOnAir = !OutputLayer.allCases.contains { c.live.isActive($0) }
                if nothingOnAir { c.live.lookID = id } else { r.add(.note, "The look was copied but not switched on, because something is on air") }
            }
            await model.loadThemes()
            return r
        }
    }
    func toggle(_ c: ProPresenterCategory) -> Binding<Bool> { Binding { self.options.categories.contains(c) } set: { if $0 { self.options.categories.insert(c) } else { self.options.categories.remove(c) } } }
    func toggle(library n: String) -> Binding<Bool> { Binding { self.options.libraries?.contains(n) ?? true } set: { if $0 { self.options.libraries?.insert(n) } else { self.options.libraries?.remove(n) } } }
}
struct SourcePage: View {
    @ObservedObject var model: InterchangeModel
    @ObservedObject var source: SourceModel
    private let two = [GridItem(.flexible(), spacing: DS.Space.xl), GridItem(.flexible())]
    var body: some View {
        Working(job: model.job(.proPresenter), model: model) {
            if let i = source.inventory { list(i) } else {
                EmptyState("tray", "No ProPresenter workspace found", hint: source.problem ?? "Choose its folder if it is on another disk. Amvon only reads it.") { Button("Choose folder…") { Task { await source.choose() } }.buttonStyle(.ds(.primary)) }
            }
        }.onAppear { source.find() }
    }
    private func count(_ c: ProPresenterCategory, _ i: ProPresenterSource.Inventory) -> Int { switch c { case .libraries: i.presentationCount; case .themes: i.themes.count; default: i.counts[c] ?? 0 } }
    private func list(_ i: ProPresenterSource.Inventory) -> some View {
        VStack(spacing: 0) {
            PanelHeader("From ProPresenter") {
                Choice("Folder of ProPresenter", current: source.source?.name ?? "", symbol: "folder", look: .pill) {
                    ForEach(source.sources) { s in Button(s.name) { source.source = s; source.read() } }
                    Divider(); Button("Choose folder…") { Task { await source.choose() } }
                }.fixedSize()
            }
            ScrollView {
                VStack(alignment: .leading, spacing: DS.Space.xxl) {
                    VStack(spacing: DS.Space.s) {
                        SectionLabel("Libraries")
                        LazyVGrid(columns: two, spacing: 2) { ForEach(i.libraries) { l in CheckRow(l.name, detail: l.presentations.count.formatted(), symbol: "books.vertical", isOn: source.toggle(library: l.name)) } }
                    }
                    VStack(spacing: DS.Space.s) {
                        SectionLabel("Everything else")
                        LazyVGrid(columns: two, spacing: 2) { ForEach(ProPresenterCategory.allCases.filter { $0 != .libraries && count($0, i) > 0 }) { c in CheckRow(c.title, detail: count(c, i).formatted(), symbol: c.symbol, isOn: source.toggle(c)) } }
                        if let none = nothing(i) { Text(none).font(DS.small).foregroundStyle(DS.ink3).frame(maxWidth: .infinity, alignment: .leading).padding(.leading, DS.Space.m) }
                    }
                    VStack(alignment: .leading, spacing: DS.Space.m) {
                        SectionLabel("How")
                        Field("If it is already in Amvon") { Segments($source.options.policy, ConflictPolicy.allCases.map { .init($0, $0.title) }) }
                        Text(source.options.policy.help).font(DS.small).foregroundStyle(DS.ink3)
                        if !i.mediaFiles.isEmpty { Toggle("Copy \(plural(i.mediaFiles.count, "media file")) too, \(ByteCountFormatter.string(fromByteCount: i.mediaBytes, countStyle: .file))", isOn: $source.options.copiesMedia).toggleStyle(.ds) }
                        if (i.counts[.looks] ?? 0) > 0 { Toggle("Switch to the look in use there", isOn: $source.options.usesLiveLook).toggleStyle(.ds) }
                        if !i.missingMacros.isEmpty { Toggle("Add empty macros for \(i.missingMacros.count) that slides call but ProPresenter lost", isOn: $source.options.createsMissingMacros).toggleStyle(.ds) }
                    }
                }.padding(DS.Space.xl)
            }
            Footer {
                Text(i.damaged.isEmpty ? "ProPresenter’s own files stay as they are" : "\(plural(i.damaged.count, "file")) cannot be read").font(DS.small).foregroundStyle(DS.ink3)
                Spacer()
                Button("Import") { source.start() }.buttonStyle(.ds(.primary)).keyboardShortcut(.defaultAction).disabled(source.options.categories.isEmpty)
            }
        }
    }
    private func nothing(_ i: ProPresenterSource.Inventory) -> String? {
        let n = ProPresenterCategory.allCases.filter { $0 != .libraries && count($0, i) == 0 }.map { $0.title.lowercased(with: nil) }
        return n.isEmpty ? nil : "None there: " + n.joined(separator: ", ")
    }
}

// MARK: Pasted text
struct LyricChoices: View {
    @ObservedObject var model: InterchangeModel
    var allowsTwoTexts = true
    var body: some View {
        let o = model.bind(\.lyrics)
        VStack(spacing: DS.Space.s) {
            Field("Lines per slide") { Counter("Lines per slide", o.linesPerSlide, in: 0...12) { $0 == 0 ? "As written" : "\($0)" } }
            Toggle("Recognise group names", isOn: o.recognisesGroups).toggleStyle(.ds).frame(minHeight: DS.Height.control)
            Toggle("Two languages", isOn: o.twoLanguages).toggleStyle(.ds).frame(minHeight: DS.Height.control)
            if o.wrappedValue.twoLanguages {
                Field("Divide") { Choice("Divide", current: o.wrappedValue.pairing.title, look: .pill) { ForEach(LyricOptions.Pairing.allCases.filter { allowsTwoTexts || $0 != .separate }, id: \.self) { p in Button(p.title) { o.wrappedValue.pairing = p } } }.fixedSize() }.help(o.wrappedValue.pairing.help)
                Field("Text boxes") { HStack(spacing: DS.Space.s) { TextField("First", text: o.firstBox).dsField(); TextField("Second", text: o.secondBox).dsField() }.frame(width: 190) }.help("A theme styles boxes by these names")
            }
            Field("Style") { ThemeMenu(model: model, choice: model.bind(\.lyricTheme)).fixedSize() }
        }
    }
}
struct TextPage: View {
    @ObservedObject var model: InterchangeModel
    @State private var slides: [ExportSlide] = []
    private struct Key: Equatable { var draft: TextDraft, lyrics: LyricOptions, theme: ThemeReference?, themes: Int }
    var body: some View {
        Working(job: model.job(.text), model: model) {
            VStack(spacing: 0) {
                PanelHeader("Paste text", detail: slides.isEmpty ? nil : plural(slides.count, "slide")) { IconButton("folder", "Take the text from a file") { Task { await load() } } }
                HStack(spacing: 0) {
                    VStack(spacing: DS.Space.m) {
                        TextField("Title", text: $model.draft.title, prompt: Text(model.draft.text.isEmpty ? "Title" : model.draft.name(model.draft.deck(model.options.lyrics)))).dsField()
                        editor("Song or other text", $model.draft.text)
                        if model.options.lyrics.twoLanguages, model.options.lyrics.pairing == .separate { editor("Second language", $model.draft.second) }
                        LyricChoices(model: model)
                    }.padding(.horizontal, DS.Space.l).padding(.bottom, DS.Space.l).frame(width: 340)
                    Hairline(vertical: true)
                    if slides.isEmpty { EmptyState("text.badge.plus", "Slides appear here", hint: "A blank line starts a new slide. A line like “Chorus” or “Verse 2” starts a group.") } else {
                        ScrollView { SlideGrid(slides: slides, minimum: 180, selected: nil, live: nil, tap: nil) { i in Text(slides[i].group).foregroundStyle(DS.ink2) }.padding(DS.Space.l) }
                    }
                }
                Footer { LibraryMenu(model: model).fixedSize(); Spacer(); Button("Create") { model.createFromText() }.buttonStyle(.ds(.primary)).keyboardShortcut(.return, modifiers: .command).disabled(slides.isEmpty) }
            }
        }.task(id: Key(draft: model.draft, lyrics: model.options.lyrics, theme: model.options.lyricTheme, themes: model.themes.count)) {
            try? await Task.sleep(for: .milliseconds(150)); if Task.isCancelled { return }
            let d = model.draft, o = model.options.lyrics, b = DeckBuilder(theme: model.ws.themeSlide(model.options.lyricTheme), groups: model.ws.groupColors.items)
            let r = await Task.detached(priority: .userInitiated) { let deck = d.deck(o); return Exporter.slides({ var p = b.presentation("", deck: deck); p.selectedArrangementID = nil; return p }(), theme: nil) }.value
            if !Task.isCancelled { slides = r }
        }.onAppear { if let q = Launch.option("--query"), model.draft.text.isEmpty, let t = try? TextImport.text(of: URL(fileURLWithPath: q)) { model.draft.text = t } }
    }
    private func editor(_ hint: String, _ text: Binding<String>) -> some View {
        TextEditor(text: text).scrollContentBackground(.hidden).padding(.vertical, DS.Space.s).padding(.horizontal, -DS.Space.xs).dsField().frame(maxHeight: .infinity)
            .overlay(alignment: .topLeading) { if text.wrappedValue.isEmpty { Text(hint).font(DS.body).foregroundStyle(DS.ink4).padding(DS.Space.m).allowsHitTesting(false) } }.accessibilityLabel(hint)
    }
    private func load() async {
        guard let u = await model.choose("Choose a text, RTF or Word file", extensions: TextImport.extensions).first else { return }
        do { let t = try await offMain { try TextImport.text(of: u) }; model.draft.text = t; if model.draft.title.isEmpty { model.draft.title = u.deletingPathExtension().lastPathComponent } }
        catch { var r = Report("Text from a file"); r.add(.failed, u.lastPathComponent, error.localizedDescription); model.job(.text).report = r }
    }
}

// MARK: Files
struct FilesPage: View {
    @ObservedObject var model: InterchangeModel
    @State private var hovering = false
    var body: some View {
        Working(job: model.job(.files), model: model) {
            if model.files.isEmpty {
                EmptyState("square.and.arrow.down.on.square", "Drop files here", hint: "Text, Word, PowerPoint, PDF, pictures, .pro presentations and Amvon bundles.") { Button("Choose files…") { Task { await model.chooseFiles() } }.buttonStyle(.ds(.primary)) }
            } else { list }
        }.takesFiles($hovering) { model.add($0) }.overlay { if hovering { RoundedRectangle(cornerRadius: DS.Radius.m, style: .continuous).strokeBorder(DS.line3, lineWidth: 2).padding(DS.Space.m).allowsHitTesting(false) } }
            .onAppear { if let q = Launch.option("--query"), model.files.isEmpty { model.add([URL(fileURLWithPath: q)]); if Launch.runs { model.importFiles() } } }
    }
    private var list: some View {
        let kinds = Set(model.files.map(FileImporter.kind))
        return VStack(spacing: 0) {
            PanelHeader("Files", detail: model.files.count.formatted()) { Button("Clear") { model.files = [] }.buttonStyle(.ds()); IconButton("plus", "Add files") { Task { await model.chooseFiles() } } }
            HStack(alignment: .top, spacing: 0) {
                ScrollView {
                    LazyVStack(spacing: 2) {
                        ForEach(model.files, id: \.self) { u in
                            let k = FileImporter.kind(u)
                            HStack(spacing: DS.Space.m) {
                                Image(systemName: k.symbol).font(DS.small).foregroundStyle(DS.ink3).frame(width: 18)
                                Text(u.lastPathComponent).lineLimit(1).truncationMode(.middle).help(u.path); Spacer(minLength: DS.Space.m)
                                Text(k.title).font(DS.small).foregroundStyle([.other, .media, .backup].contains(k) ? DS.warn : DS.ink3)
                                IconButton("xmark", "Remove from the list", size: 24) { model.files.removeAll { $0 == u } }
                            }.dsRow()
                        }
                    }.padding(DS.Space.m)
                }
                if !kinds.isDisjoint(with: [.text, .powerPoint, .picture, .presentation, .bundle, .pdf]) {
                    Hairline(vertical: true)
                    ScrollView {
                        VStack(alignment: .leading, spacing: DS.Space.xl) {
                            if kinds.contains(.text) { VStack(spacing: DS.Space.s) { SectionLabel("Text"); LyricChoices(model: model, allowsTwoTexts: false) } }
                            if kinds.contains(.powerPoint) {
                                VStack(alignment: .leading, spacing: DS.Space.s) {
                                    SectionLabel("PowerPoint"); Segments(model.bind(\.powerPoint), PowerPoint.Mode.allCases.map { .init($0, $0.title) })
                                    Text(model.options.powerPoint.help).font(DS.small).foregroundStyle(DS.ink3)
                                    if model.options.powerPoint == .text, !kinds.contains(.text) { Field("Style") { ThemeMenu(model: model, choice: model.bind(\.lyricTheme)).fixedSize() } }
                                }
                            }
                            if kinds.contains(.picture) { VStack(spacing: DS.Space.s) { SectionLabel("Pictures"); Field("On the slide") { Segments(model.bind(\.fillsPictures), [.init(false, "Whole"), .init(true, "Fill")]) } } }
                            if !kinds.isDisjoint(with: [.presentation, .bundle]) { VStack(alignment: .leading, spacing: DS.Space.s) { SectionLabel("If it is already in Amvon"); Segments(model.bind(\.filePolicy), ConflictPolicy.allCases.map { .init($0, $0.title) }) } }
                        }.padding(DS.Space.l)
                    }.frame(width: 340)
                }
            }.frame(maxHeight: .infinity, alignment: .top)
            Footer { LibraryMenu(model: model).fixedSize(); Spacer(); Button("Import") { model.importFiles() }.buttonStyle(.ds(.primary)).keyboardShortcut(.defaultAction) }
        }
    }
}
