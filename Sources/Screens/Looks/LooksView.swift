import AppKit
import Combine
import SwiftUI
import Core
import ProFormat
import Render

/// Which Look the window is on: the one on air, or a saved one.
enum LookChoice: Hashable { case live, saved(UUID) }

struct LooksView: View {
    let model: ScreensModel
    @ObservedObject private var looks: LookController
    @ObservedObject private var live: LiveState
    @ObservedObject private var screens: Store<ScreenSpec>
    @State private var choice = LookChoice.live
    @State private var deleting: LookSpec?
    @State private var naming = false
    @State private var name = ""
    @State private var room = 700.0
    init(model m: ScreensModel) { model = m; looks = m.looks; live = m.context.live; screens = m.context.workspace.screens }

    private var shown: LookSpec { if case .saved(let id) = choice { looks.presets.first { $0.id == id } ?? looks.current } else { looks.current } }
    private var isLive: Bool { if case .saved(let id) = choice { !looks.presets.contains { $0.id == id } } else { true } }
    private func edit(_ f: @escaping (inout LookSpec) -> Void) { if case .saved(let id) = choice, !isLive { looks.edit(id, f) } else { looks.editLive(f) } }

    var body: some View {
        let audience = screens.items.filter { !$0.isStage }
        HStack(spacing: 0) {
            VStack(spacing: 0) {
                liveRow.padding(.horizontal, DS.Space.m).padding(.vertical, DS.Space.m)
                Hairline()
                PanelHeader("Presets") { IconButton("plus", "New Look") { choice = .saved(looks.create()) } }
                ScrollView { LazyVStack(alignment: .leading, spacing: 2) { ForEach(looks.presets, content: row) }.padding(.horizontal, DS.Space.m).padding(.bottom, DS.Space.m) }
            }.frame(width: 240)
            Hairline(vertical: true)
            VStack(spacing: 0) {
                header
                Hairline()
                if audience.isEmpty { EmptyState("display", "No audience screens", hint: "A Look says what each audience screen shows.") { Button("Set up screens") { model.section = .screens }.buttonStyle(.ds(.primary)) } }
                else {
                    ScrollView {
                        VStack(alignment: .leading, spacing: DS.Space.l) {
                            ScrollView(.horizontal) { LookMatrix(context: model.context, look: shown, isLive: isLive, screens: audience, edit: edit, editMasks: { model.mask = $0; model.section = .masks }, room: room) }.scrollIndicators(.automatic)
                                .onGeometryChange(for: Double.self) { $0.size.width } action: { room = $0 }
                            StyleChecks(context: model.context, documents: model.context.documents, look: shown, screens: audience)
                        }.padding(.horizontal, DS.Space.xl).padding(.vertical, DS.Space.l)
                    }
                    Hairline()
                    ChangeBar(transition: Binding(get: { shown.transition }, set: { t in edit { $0.transition = t } })).padding(.horizontal, DS.Space.xl).frame(height: 52)
                }
            }
        }
        .onDisappear { model.outputs.keepIdentifying(false) }
        .alert("Delete “\(deleting?.name ?? "")”?", isPresented: Binding(get: { deleting != nil }, set: { if !$0 { deleting = nil } })) {
            Button("Cancel", role: .cancel) {}; Button("Delete", role: .destructive) { if let d = deleting { looks.delete(d.id); choice = .live } }
        } message: { Text("The screens keep what they show now. Slides and macros that use this Look will do nothing. This cannot be undone.") }
        .alert("Save as a new Look", isPresented: $naming) { TextField("Name", text: $name); Button("Cancel", role: .cancel) {}; Button("Save") { looks.saveLive(as: name.trimmingCharacters(in: .whitespacesAndNewlines)); choice = .live } }
    }
    /// What the screens follow at this moment. Changes made here are seen at once and stay out of the preset until they are saved.
    private var liveRow: some View {
        SideRow("Live", selected: isLive) { choice = .live } trailing: {
            Text(looks.current.name + (looks.isEdited ? " •" : "")).font(DS.small).foregroundStyle(DS.ink3).lineLimit(1).help(looks.isEdited ? "With changes that are not saved" : looks.current.name)
            if live.audienceEnabled { Circle().fill(DS.live).frame(width: 7, height: 7).help("On air") }
        }.accessibilityValue(looks.current.name + (looks.isEdited ? ", changed" : ""))
    }
    private func row(_ l: LookSpec) -> some View {
        SideRow(l.name, selected: !isLive && choice == .saved(l.id)) { choice = .saved(l.id) } trailing: { if l.id == looks.current.id { Image(systemName: "checkmark").font(DS.caption).foregroundStyle(DS.ink3).help("Live") } }
            .contextMenu {
                Button("Make live") { looks.use(l.id) }; Button("Duplicate") { if let n = looks.duplicate(l.id) { choice = .saved(n) } }
                Button("Move up") { model.context.workspace.looks.move(l.id, by: -1) }.disabled(l.id == looks.presets.first?.id); Button("Move down") { model.context.workspace.looks.move(l.id, by: 1) }.disabled(l.id == looks.presets.last?.id)
                Divider(); Button("Delete…") { deleting = l }.disabled(looks.presets.count < 2)
            }
    }
    private var header: some View {
        HStack(spacing: DS.Space.m) {
            NameField("Name", shown.name) { looks.rename(shown.id, $0) }.frame(width: 220).id(shown.id)
            if isLive, looks.isEdited { Text("Changed").font(DS.small).foregroundStyle(DS.ink3) }
            Spacer(minLength: 0)
            Identify(outputs: model.outputs)
            if isLive {
                if looks.isEdited, looks.preset != nil { Button("Undo") { looks.revert() }.buttonStyle(.ds()).help("Back to the saved Look") }
                Button("Save") { looks.saveLive() }.buttonStyle(.ds(.primary)).disabled(!looks.isEdited).help("Keep the changes in “\(looks.current.name)”")
                IconMenu("ellipsis", "More") { Button("Save as a new Look…") { name = looks.current.name + " 2"; naming = true } }
            } else {
                Button("Make live") { looks.use(shown.id); choice = .live }.buttonStyle(.ds(.primary)).help("Show this Look on the screens")
                IconMenu("ellipsis", "More") { Button("Duplicate") { if let n = looks.duplicate(shown.id) { choice = .saved(n) } }; Divider(); Button("Delete…") { deleting = shown }.disabled(looks.presets.count < 2) }
            }
        }.padding(.horizontal, DS.Space.xl).frame(height: 56)
    }
}
private struct Identify: View {
    @ObservedObject var outputs: OutputController
    var body: some View { Toggle("Identify displays", isOn: Binding(get: { outputs.isIdentifying }, set: { outputs.keepIdentifying($0) })).toggleStyle(.ds).fixedSize().help("Shows a number on every display") }
}
/// How one Look turns into the next.
private struct ChangeBar: View {
    @Binding var transition: Core.Transition
    var body: some View {
        HStack(spacing: DS.Space.l) {
            Image(systemName: "square.on.square").font(DS.title).foregroundStyle(DS.ink3).accessibilityHidden(true)
            Choice("Change of Look", current: TransitionFields.title(transition.kind)) { ForEach(Core.Transition.Kind.allCases, id: \.self) { k in Tick(TransitionFields.title(k), k == transition.kind) { transition.kind = k } } }.frame(width: 190)
            if transition.kind != .cut {
                SlimSlider("Seconds", value: Binding(get: { min(transition.duration, 5) }, set: { transition.duration = ($0 * 10).rounded() / 10 }), in: 0...5).frame(width: 180)
                NumberField("Seconds", $transition.duration, in: 0...10, width: 48, decimals: 1); Text("s").font(DS.body).foregroundStyle(DS.ink3)
            }
            Spacer(minLength: 0)
        }
    }
}

/// Layers down, screens across, from the front of the picture to its back. A white dot means the screen shows the layer.
private struct LookMatrix: View {
    let context: AppContext, look: LookSpec, isLive: Bool, screens: [ScreenSpec], edit: (@escaping (inout LookSpec) -> Void) -> Void, editMasks: (UUID?) -> Void
    /// The room for the whole table; with many screens the columns get narrower before the table starts to scroll.
    let room: Double
    private var column: Double { min(176, max(120, (room - 150) / Double(max(screens.count, 1)) - DS.Space.l)) }
    var body: some View {
        Grid(alignment: .leading, horizontalSpacing: DS.Space.l, verticalSpacing: 0) {
            GridRow(alignment: .bottom) {
                Color.clear.frame(width: 150, height: 1)
                ForEach(screens) { s in
                    VStack(alignment: .leading, spacing: DS.Space.s) {
                        LookPreview(context: context, screenID: s.id, look: isLive ? nil : look).aspectRatio(s.size.width / max(s.size.height, 1), contentMode: .fit).clipShape(.rect(cornerRadius: DS.Radius.s, style: .continuous)).overlay { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(DS.line2) }
                        Text(s.name).font(DS.strong).lineLimit(1)
                    }.frame(width: column).padding(.bottom, DS.Space.m)
                }
            }
            line("Mask", "circle.dashed", height: 40) { s in MaskPicker(store: context.workspace.masks, mask: Binding(get: { look.screen(s.id).mask }, set: { m in change(s) { $0.mask = m } }), edit: editMasks).frame(width: column) }
            layer(.timers, "Timers", "timer"); layer(.props, "Props", "seal"); layer(.announcements, "Announcements", "megaphone")
            line("Presentation", "rectangle.on.rectangle", height: 40) { s in ThemePicker(context: context, theme: Binding(get: { look.screen(s.id).theme }, set: { t in change(s) { $0.theme = t } })).frame(width: column) }.help("The style of the words. Every song can take that of one theme slide; its file does not change.")
            layer(.slide, "Slide", "text.alignleft", isPart: true); layer(.media, "Media", "photo", isPart: true)
            layer(.videoInput, "Video input", "video")
        }
    }
    @ViewBuilder private func line<Cell: View>(_ name: String, _ symbol: String, height: Double, isPart: Bool = false, @ViewBuilder cell: @escaping (ScreenSpec) -> Cell) -> some View {
        if !isPart { Hairline().gridCellColumns(screens.count + 1) }
        GridRow {
            HStack(spacing: DS.Space.m) { Image(systemName: symbol).frame(width: 18); Text(name) }.font(isPart ? DS.small : DS.body).foregroundStyle(isPart ? DS.ink3 : DS.ink2).padding(.leading, isPart ? DS.Space.xxl : 0).frame(height: height)
            ForEach(screens) { s in cell(s) }
        }
    }
    private func layer(_ l: OutputLayer, _ name: String, _ symbol: String, isPart: Bool = false) -> some View { line(name, symbol, height: isPart ? 28 : 32, isPart: isPart) { s in cell(l, name, s, height: isPart ? 28 : 32) } }
    private func change(_ s: ScreenSpec, _ f: @escaping (inout LookSpec.Screen) -> Void) { edit { l in var x = l.screen(s.id); f(&x); l.screens[s.id] = x } }
    private func cell(_ l: OutputLayer, _ name: String, _ s: ScreenSpec, height: Double) -> some View {
        let on = look.screen(s.id).layers.contains(l)
        return Button { change(s) { if on { $0.layers.remove(l) } else { $0.layers.insert(l) } } } label: {
            ZStack { Circle().fill(on ? .white : .clear).overlay { Circle().strokeBorder(on ? .clear : DS.line3, lineWidth: 1) }; if on { Image(systemName: "checkmark").font(DS.caption.weight(.bold)).foregroundStyle(.black) } }
                .frame(width: 20, height: 20).frame(width: column, height: height, alignment: .leading).contentShape(.rect)
        }.buttonStyle(.plain).help("\(on ? "Hide" : "Show") \(name.lowercased()) on \(s.name)").accessibilityLabel("\(name) on \(s.name)").accessibilityValue(on ? "Shown" : "Hidden").accessibilityAddTraits(on ? .isSelected : [])
    }
}

/// A screen as another Look would show it.
private struct LookPreview: NSViewRepresentable {
    let context: AppContext, screenID: UUID, look: LookSpec?
    func makeNSView(context c: Context) -> OutputView { let v = OutputView(context: context, screenID: screenID); v.look = look; return v }
    func updateNSView(_ v: OutputView, context c: Context) { if v.screenID != screenID { v.screenID = screenID }; if v.look != look { v.look = look } }
}

/// Every theme on disk, read again whenever a menu that needs them appears.
struct ThemePicker: View {
    let context: AppContext
    @Binding var theme: ThemeReference?
    @State private var themes: [(name: String, slides: [(id: String, name: String)])] = []
    var body: some View {
        Choice("Text style", current: title) {
            Tick("As in the song", theme == nil) { theme = nil }
            if !themes.isEmpty { Divider() }
            ForEach(themes, id: \.name) { t in Menu(t.name) { ForEach(t.slides, id: \.id) { s in Tick(s.name, theme == ThemeReference(theme: t.name, slideID: s.id)) { theme = ThemeReference(theme: t.name, slideID: s.id) } } } }
            if themes.isEmpty { Button("No themes yet. Make one in the theme editor.") {}.disabled(true) }
        }.help(title).onAppear(perform: load).onHover { if $0 { load() } }
    }
    private var title: String {
        guard let t = theme else { return "As in the song" }
        guard let m = themes.first(where: { $0.name == t.theme }) else { return themes.isEmpty ? t.theme : "\(t.theme) (missing)" }
        return "\(m.name) · \(m.slides.first { $0.id == t.slideID }?.name ?? "missing slide")"
    }
    private func load() { themes = context.workspace.themeNames().compactMap { n in context.workspace.theme(n).map { t in (n, t.slides.enumerated().map { ($1.id, $1.name.isEmpty ? "Slide \($0 + 1)" : $1.name) }) } } }
}
private struct MaskPicker: View {
    @ObservedObject var store: Store<MaskSpec>
    @Binding var mask: UUID?
    let edit: (UUID?) -> Void
    var body: some View {
        Choice("Mask", current: mask.map { m in store.items.first { $0.id == m }?.name ?? "Missing" } ?? "None") {
            Tick("None", mask == nil) { mask = nil }; Divider(); ForEach(store.items) { m in Tick(m.name, m.id == mask) { mask = m.id } }
            Divider(); Button("Edit masks…") { edit(mask) }
        }
    }
}

/// The Look on air, one click away in the toolbar.
struct LookPicker: View {
    let model: ScreensModel
    @ObservedObject private var looks: LookController
    init(model m: ScreensModel) { model = m; looks = m.looks }
    var body: some View {
        Menu {
            ForEach(looks.presets) { l in Tick(l.name, l.id == looks.current.id) { looks.use(l.id) } }
            if looks.isEdited { Divider(); Button("Save changes to “\(looks.current.name)”") { looks.saveLive() }; Button("Undo changes") { looks.revert() } }
            Divider(); Button("Edit Looks…") { model.open(.looks) }
        } label: {
            HStack(spacing: DS.Space.s) { Image(systemName: "square.3.layers.3d").font(DS.small); Text(looks.current.name + (looks.isEdited ? " •" : "")).lineLimit(1).frame(maxWidth: 160, alignment: .leading).fixedSize(); Image(systemName: "chevron.down").font(DS.caption).foregroundStyle(DS.ink3) }
                .font(DS.strong).padding(.horizontal, DS.Space.l).frame(height: DS.Height.control).overlay { Capsule(style: .circular).strokeBorder(DS.line2) }.contentShape(.capsule)
        }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize().help(looks.isEdited ? "Look, with changes that are not saved" : "Look").accessibilityLabel("Look").accessibilityValue(looks.current.name)
    }
}

/// Says in time what the common style hides: boxes off the screen, and words that do not fit.
private struct StyleChecks: View {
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
