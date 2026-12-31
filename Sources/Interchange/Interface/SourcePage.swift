import SwiftUI
import Core
import ProFormat
import Render

/// What a workspace of ProPresenter holds and what of it is to be copied.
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
