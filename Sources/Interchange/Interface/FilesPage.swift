import SwiftUI
import Core
import ProFormat
import Render

/// Files of any kind on their way into the workspace.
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
