import AppKit
import Combine
import SwiftUI
import Core
import ProFormat
import Render

/// Says in time what the common style hides: boxes off the screen, and words that do not fit.
struct StyleChecks: View {
    let context: AppContext
    @ObservedObject var documents: DocumentStore
    let look: LookSpec, screens: [ScreenSpec]
    struct Result: Identifiable { var id: UUID { screen.id }; var screen: ScreenSpec, ref: ThemeReference, outside: [ThemeFit.Outside], overflows: [ThemeFit.Overflow], theme: ProSlide? }
    @State private var results: [Result] = []
    @State private var song = ""
    @State private var stamp = 0
    @State private var shrinking: ThemeReference?
    @State private var failure: String?
    @State private var listed: UUID?
    private struct Key: Equatable { var themes: [ThemeReference?]; var document: URL?; var stamp: Int; var screens: [UUID] }

    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.s) {
            if !results.isEmpty { SectionLabel(song.isEmpty ? "Text style" : "Text style with “\(song)”") }
            ForEach(results) { r in
                if r.theme == nil { Notice("The theme “\(r.ref.theme)” for \(r.screen.name) was not found. Songs show their own style.") }
                else if !r.overflows.isEmpty {
                    let n = Set(r.overflows.map(\.cue)).count
                    Notice("\(n) slide\(n == 1 ? "" : "s") will be cut off on \(r.screen.name): the text is taller than its box in the theme.") {
                        Button("Show") { listed = r.id }.buttonStyle(.ds()).popover(isPresented: Binding(get: { listed == r.id }, set: { if !$0 { listed = nil } }), arrowEdge: .bottom) { OverflowList(overflows: r.overflows, theme: r.theme, song: documents.current) }
                        Button("Shrink to fit…") { shrinking = r.ref }.buttonStyle(.ds(.outline))
                    }
                } else if !song.isEmpty { Notice("Every slide fits on \(r.screen.name).", symbol: "checkmark.circle", color: DS.good) }
                if !r.outside.isEmpty { Notice(outsideText(r), symbol: "eye.slash", color: DS.ink3) }
            }
        }
        .task(id: Key(themes: screens.map { look.screen($0.id).theme }, document: documents.current?.url, stamp: stamp, screens: screens.map(\.id))) { await check() }
        // Edits to the song and to the theme count too.
        .onReceive(documents.current.map { $0.$content.dropFirst().debounce(for: .seconds(0.5), scheduler: DispatchQueue.main).map { _ in () }.eraseToAnyPublisher() } ?? Empty().eraseToAnyPublisher()) { stamp += 1 }
        .onReceive(NotificationCenter.default.publisher(for: NSWindow.didBecomeKeyNotification)) { _ in stamp += 1 }
        .alert("Let this theme make long text smaller?", isPresented: Binding(get: { shrinking != nil }, set: { if !$0 { shrinking = nil } })) {
            Button("Cancel", role: .cancel) {}
            Button("Shrink to fit") { guard let r = shrinking else { return }; do { try ThemeFit.turnOnShrinking(r, in: context.workspace) } catch { failure = error.localizedDescription }; stamp += 1 }
        } message: { Text("Text that is too tall becomes smaller until it fits. This changes the theme slide for every song. A copy of the theme goes to Backups first.") }
        .alert("The theme was not changed", isPresented: Binding(get: { failure != nil }, set: { if !$0 { failure = nil } })) { Button("OK") {} } message: { Text(failure ?? "") }
    }
    private func outsideText(_ r: Result) -> String {
        let gone = r.outside.filter { $0.hidden > 0.98 }.map { "“\($0.name)”" }, partly = r.outside.filter { $0.hidden <= 0.98 }.map { "“\($0.name)”" }
        return [gone.isEmpty ? nil : "\(gone.formatted(.list(type: .and))) \(gone.count == 1 ? "is" : "are") outside the screen, so nobody sees \(gone.count == 1 ? "it" : "them") on \(r.screen.name).",
                partly.isEmpty ? nil : "\(partly.formatted(.list(type: .and))) \(partly.count == 1 ? "sticks" : "stick") out of the screen on \(r.screen.name)."].compactMap { $0 }.joined(separator: " ")
    }
    private func check() async {
        let ws = context.workspace, doc = documents.current, slides = doc?.sequence() ?? []
        let asked = screens.compactMap { s in look.screen(s.id).theme.map { (s, $0, ws.themeSlide($0)) } }
        let work = asked.map { a in (a, a.2.map(ThemeFit.outside) ?? []) }
        let found = await Task.detached(priority: .utility) { work.map { w in w.0.2.map { ThemeFit.overflows($0, slides) } ?? [] } }.value
        guard !Task.isCancelled else { return }
        song = doc?.content.name ?? ""
        results = zip(work, found).map { w, o in Result(screen: w.0.0, ref: w.0.1, outside: w.1, overflows: o, theme: w.0.2) }
    }
}
private struct OverflowList: View {
    let overflows: [ThemeFit.Overflow], theme: ProSlide?, song: PresentationDocument?
    var body: some View {
        ScrollView {
            LazyVStack(alignment: .leading, spacing: DS.Space.m) {
                ForEach(overflows) { o in
                    HStack(spacing: DS.Space.l) {
                        if let s = song?.content.cue(o.cue)?.slide { SlideThumbnail(Theming.apply(theme, to: s), width: 130).clipShape(.rect(cornerRadius: DS.Radius.s)) }
                        VStack(alignment: .leading, spacing: 2) { Text("\(o.position) · \(o.group)").font(DS.strong); Text(o.words).font(DS.small).foregroundStyle(DS.ink3).lineLimit(2); Text("Text \(Int((o.excess * 100).rounded())) % of the height of “\(o.box)”").font(DS.caption).foregroundStyle(DS.ink4) }
                        Spacer(minLength: 0)
                    }
                }
            }.padding(DS.Space.l)
        }.frame(width: 420, height: min(420, Double(overflows.count) * 86 + 24)).background(DS.panel).foregroundStyle(DS.ink)
    }
}
