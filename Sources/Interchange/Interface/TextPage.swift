import SwiftUI
import Core
import ProFormat
import Render

/// How a text is divided into slides.
struct LyricChoices: View {
    @ObservedObject var model: InterchangeModel
    var allowsTwoTexts = true
    var body: some View {
        let o = model.bind(\.lyrics)
        VStack(spacing: DS.Space.s) {
            Field("Lines per slide") { CountField("Lines per slide", o.linesPerSlide, in: 1...12, zero: "As written", width: 96) }
            Toggle("Recognise group names", isOn: o.recognisesGroups).toggleStyle(.ds).frame(minHeight: DS.Height.control)
            Toggle("Two languages", isOn: o.twoLanguages).toggleStyle(.ds).frame(minHeight: DS.Height.control)
            if o.wrappedValue.twoLanguages {
                Field("Divide") { Choice("Divide", current: o.wrappedValue.pairing.title, look: .pill) { ForEach(LyricOptions.Pairing.allCases.filter { allowsTwoTexts || $0 != .separate }, id: \.self) { p in Button(p.title) { o.wrappedValue.pairing = p } } }.fixedSize() }.help(o.wrappedValue.pairing.help)
                Field("Text boxes") { BoxNames(first: o.firstBox, second: o.secondBox) }.help("A theme styles boxes by these names")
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
