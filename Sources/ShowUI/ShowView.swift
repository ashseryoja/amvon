import AppKit
import Core
import ProFormat
import Render
import SwiftUI

/// The main view: slides of the open presentation, ready to be shown.
struct ShowView: View {
    static let gap = 14.0
    @ObservedObject var model: ShowModel
    @ObservedObject var advance: AutoAdvance
    var body: some View {
        VStack(spacing: 0) {
            if let d = model.document {
                ShowHeader(model: model, title: d.url.deletingPathExtension().lastPathComponent)
                if let e = model.problem { ProblemBar(model: model, error: e) }
                if model.showsArrangements { Hairline(); ArrangementEditor(model: model) }
                Hairline()
                if model.entries.isEmpty { nothing } else { SlideBoard(model: model).environment(\.app, model.context) }
                Hairline()
                ShowFooter(model: model, advance: advance)
            } else {
                // A new workspace offers to bring everything over first, when a module can do that.
                if model.library.presentations.isEmpty, model.context.workspace.libraries.count < 2, let bring = model.context.ui.menuItems.first(where: { $0.title.hasPrefix("Import from ProPresenter") }) {
                    EmptyState("square.and.arrow.down", "Welcome to Amvon", hint: "Bring over your songs, themes and screens. ProPresenter keeps its own copy.") {
                        Button("Import from ProPresenter") { bring.action() }.buttonStyle(.ds(.primary))
                        Button("New presentation") { model.library.newPresentation() }.buttonStyle(.ds(.outline))
                    }
                } else { EmptyState("rectangle.on.rectangle", "Nothing open", hint: "Choose a presentation on the left, or start a new one.") {
                    Button("New presentation") { model.library.newPresentation() }.buttonStyle(.ds(.primary))
                    Button("Search") { model.library.focusSearch.send() }.buttonStyle(.ds(.outline))
                } }
            }
        }
        .background(ResponderHost(model: model))
        .sheet(item: $model.sheet) { SheetView(sheet: $0, model: model) }
    }
    private var nothing: some View {
        EmptyState("rectangle.dashed", "No slides", hint: model.arrangementID == nil ? "Add the first slide." : "This arrangement has no groups yet.") {
            if model.arrangementID == nil { Button("Add slide") { model.addSlide() }.buttonStyle(.ds(.primary)) } else { Button("Edit arrangement") { model.showsArrangements = true }.buttonStyle(.ds(.primary)) }
        }
    }
}
private struct ResponderHost: NSViewRepresentable {
    let model: ShowModel
    func makeNSView(context: Context) -> SlideResponder { let v = SlideResponder(); v.model = model; return v }
    func updateNSView(_ v: SlideResponder, context: Context) {}
}

/// Name, arrangement, ways to look at the slides.
struct ShowHeader: View {
    @ObservedObject var model: ShowModel
    let title: String
    /// What there is room for: first the size slider goes, then the name of the arrangement.
    enum Room { case full, medium, small }
    @State private var width = 0.0
    // Chosen from the width: trying out all three forms would measure each of them on every change in the window.
    var body: some View {
        let long = DS.displayWidth(title), name = DS.displayWidth(model.arrangementName), rest = 326 + (model.liveElsewhere == nil ? 0 : 200.0)
        header(width >= rest + long + name + 100 ? .full : width >= rest + long + name ? .medium : .small)
            .onGeometryChange(for: Double.self) { $0.size.width } action: { width = $0 }
    }
    private func header(_ room: Room) -> some View {
        PanelHeader(title, detail: "\(model.entries.count)") {
            if let u = model.liveElsewhere {
                Button { if let d = try? model.context.documents.document(u) { model.context.documents.current = d } } label: { HStack(spacing: DS.Space.s) { Circle().fill(DS.live).frame(width: 7, height: 7); Text(u.deletingPathExtension().lastPathComponent).lineLimit(1) } }
                    .buttonStyle(.ds(.outline)).help("On air now. Click to go there.").frame(maxWidth: 200)
            }
            LayerMenu(model: model)
            ArrangementMenu(model: model, isShort: room == .small)
            Segments(model.binding(\.style), [.init(.grid, "Grid", symbol: "square.grid.2x2"), .init(.list, "List", symbol: "list.bullet"), .init(.text, "Text only", symbol: "text.alignleft")], iconsOnly: true)
            if room == .full { SlimSlider("Slide size", value: model.binding(\.size), in: 120...520).frame(width: 84).help("Slide size") }
            Menu {
                Toggle("Draw slides in the theme of the current look", isOn: model.binding(\.usesTheme))
                Toggle("Show background pictures", isOn: model.binding(\.showsMedia))
                Divider()
                Toggle("Click shows the slide", isOn: model.binding(\.clickShows))
                Toggle("Go on with the next playlist entry", isOn: model.binding(\.continuesPlaylist))
            } label: { Image(systemName: "ellipsis").font(DS.body).foregroundStyle(DS.ink2).frame(width: DS.Height.control, height: DS.Height.control).contentShape(.circle) }
                .menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize().help("View options").accessibilityLabel("View options")
        }
    }
}
/// Where the slides of a presentation go. White while they are announcements, so that it is seen before the first click.
struct LayerMenu: View {
    @ObservedObject var model: ShowModel
    var body: some View {
        let on = model.announces
        Menu { if let d = model.document { LayerChoice(library: model.library, urls: [d.url]) } } label: {
            Image(systemName: on ? "megaphone.fill" : "megaphone").font(DS.body).foregroundStyle(on ? .black : DS.ink2).frame(width: DS.Height.control, height: DS.Height.control).background(on ? .white : .clear, in: .circle).contentShape(.circle)
        }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize()
            .help(on ? "These slides are announcements: they play over the main slides, on their own layer" : "Layer: main slides. Announcements play over them, on a layer of their own")
            .accessibilityLabel("Layer").accessibilityValue(on ? "Announcements" : "Main slides")
    }
}
/// The two layers slides can go to, for one presentation or several.
struct LayerChoice: View {
    @ObservedObject var library: LibraryModel
    let urls: [URL]
    var body: some View {
        let some = urls.contains(where: library.isAnnouncement), all = urls.allSatisfy(library.isAnnouncement)
        Section("Show on layer") {
            Toggle(isOn: Binding { !some } set: { _ in library.setAnnouncement(false, urls) }) { Label("Main slides", systemImage: "rectangle.on.rectangle") }
            Toggle(isOn: Binding { all } set: { _ in library.setAnnouncement(true, urls) }) { Label("Announcements", systemImage: "megaphone") }
        }
    }
}
/// The way out when the open presentation could not be saved. What happened was already said in a message; the reason stays in the tooltip.
struct ProblemBar: View {
    let model: ShowModel, error: Error
    var body: some View {
        HStack(spacing: DS.Space.m) {
            Image(systemName: "exclamationmark.triangle").foregroundStyle(DS.warn)
            Text("Your changes are not in the file yet.").font(DS.small).foregroundStyle(DS.ink).lineLimit(1)
            Spacer(minLength: DS.Space.m)
            Button("Reload") { model.reloadFromDisk() }.buttonStyle(.ds()).help("Open the version on disk and drop the changes made here")
            Button("Save a copy") { model.saveCopy() }.buttonStyle(.ds(.outline)).help("Keep the changes made here in a new presentation")
        }.padding(.horizontal, DS.Space.l).padding(.vertical, DS.Space.m).background(DS.warn.opacity(0.10)).help(error.localizedDescription)
    }
}

/// The slides themselves.
struct SlideBoard: View {
    @ObservedObject var model: ShowModel
    @Environment(\.accessibilityReduceMotion) private var still
    /// Where the last slide ends. Nothing is drawn after it, so it needs no redrawing.
    private final class End {
        private var id = ""
        private(set) var y = Double.infinity
        func set(_ i: String, _ v: Double) { id = i; y = v }
        func forget(_ i: String) { if id == i { y = .infinity } }
    }
    @State private var end = End()
    var body: some View {
        let o = model.options
        GeometryReader { area in ScrollViewReader { proxy in
            ScrollView {
                Group {
                    if o.style == .list {
                        LazyVStack(spacing: 2) { ForEach(model.entries) { e in item(e, vertical: true) { SlideRow(entry: e, facts: model.facts[e.cueID.key], state: state(e), theme: model.theme(for: e.info), options: o, find: model.findMedia).equatable() } } }.padding(DS.Space.m)
                    } else {
                        let width = o.style == .text ? max(o.size, 200) : o.size
                        let columns = max(1, Int((area.size.width - 2 * DS.Space.xl + ShowView.gap) / (width + ShowView.gap)))
                        LazyVGrid(columns: Array(repeating: GridItem(.flexible(maximum: width * 1.6), spacing: ShowView.gap, alignment: .top), count: columns), spacing: DS.Space.l) {
                            ForEach(model.entries) { e in item(e, vertical: false) { SlideCell(entry: e, facts: model.facts[e.cueID.key], state: state(e), theme: model.theme(for: e.info), options: o, find: model.findMedia, endsRow: (e.position + 1) % columns == 0).equatable() } }
                        }.padding(DS.Space.xl)
                    }
                }.frame(maxWidth: .infinity, minHeight: area.size.height, alignment: .top).background { Color.clear.contentShape(.rect).onTapGesture { model.selection = []; model.side = .slides; model.takeKeys() } }
            }
            .onReceive(model.reveal) { id in withAnimation(still ? nil : DS.Motion.base) { proxy.scrollTo(id) } }
            .onAppear { if let id = model.place { proxy.scrollTo(id, anchor: .center) } }
            .contextMenu { Button("Add slide") { model.addSlide() }; PasteButton("Paste") { model.paste() }; Button("Select all") { model.selectAll() } }
            .onDrop(of: [DropTypes.slides], delegate: BoardDrop(model: model) { end.y })
            .coordinateSpace(.named("board"))
        } }
    }
    private func state(_ e: SlideEntry) -> CellState {
        CellState(selected: model.selection.contains(e.id), live: model.liveID == e.id, announced: model.announcedID == e.id, typed: !model.typed.isEmpty && model.typed == "\(e.position + 1)", mark: model.mark?.row == e.id ? model.mark : nil)
    }
    /// The picture of a slide inside its cell or row.
    private func picture(_ r: CGRect, _ e: SlideEntry, row: Bool) -> CGRect {
        let size = e.info.slide?.size ?? ProSize(16, 9), w = row ? SlideRow.height(model.options) * 16 / 9 : r.width, h = w * size.height / max(1, size.width)
        return CGRect(x: r.minX + (row ? SlideRow.lead : 0), y: r.maxY - h, width: w, height: h)
    }
    private func item<V: View>(_ e: SlideEntry, vertical: Bool, @ViewBuilder _ content: () -> V) -> some View {
        content()
            .onTapGesture { model.click(e.id, NSEvent.modifierFlags, count: NSApp.currentEvent?.clickCount ?? 1) }
            .accessibilityAction { model.select(e.id); model.show(e) }
            .contextMenu { SlideMenu(model: model, id: e.id) }
            .onDrag {
                let ids = model.selection.contains(e.id) ? model.selection : [e.id]
                model.dragged = ids
                let p = NSItemProvider(); p.suggestedName = "Slides"
                let data = model.document.flatMap { SlideClip(model.targets(e.id), from: $0.content) }.flatMap { try? JSONEncoder().encode($0) } ?? Data()
                p.registerDataRepresentation(forTypeIdentifier: DragKind.slides, visibility: .ownProcess) { $0(data, nil); return nil }
                return p
            }
            // The areas of neighbours meet in the middle of the gap, so there is no place between two slides that takes nothing.
            .background { GeometryReader { g in Color.clear.onDrop(of: DropTypes.slideTargets, delegate: SlideDrop(model: model, id: e.id, length: vertical ? g.size.height : g.size.width, vertical: vertical)) }.padding(vertical ? .vertical : .horizontal, vertical ? -1 : -ShowView.gap / 2).padding(.vertical, vertical ? 0 : -DS.Space.l / 2) }
            .background { if e.position == model.entries.count - 1 { GeometryReader { g in let y = g.frame(in: .named("board")).maxY; Color.clear.onAppear { end.set(e.id, y) }.onChange(of: y) { end.set(e.id, $1) }.onDisappear { end.forget(e.id) } } } }
            .background { if let q = model.quick, q.id == e.id { SlidePlace { model.openQuickEdit(e, at: picture($0, e, row: vertical), within: $1, in: $2) }.id(q.turn) } }
            .id(e.id)
    }
}

/// Lies behind a slide and says where on the screen it is, once it stands still: the list may be scrolling to it.
private struct SlidePlace: NSViewRepresentable {
    /// Its place, the place of the whole list, and their window.
    let found: (CGRect, CGRect, NSWindow) -> Void
    final class Spot: NSView {
        var found: (CGRect, CGRect, NSWindow) -> Void = { _, _, _ in }
        override func hitTest(_ p: NSPoint) -> NSView? { nil }
        override func viewDidMoveToWindow() { super.viewDidMoveToWindow(); if window != nil { look(nil, 20) } }
        private func look(_ last: CGRect?, _ tries: Int) {
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.04) { [weak self] in
                guard let self, let w = self.window else { return }
                let now = self.convert(self.bounds, to: nil)
                if now == last || tries == 0 { self.found(w.convertToScreen(now), w.convertToScreen(self.enclosingScrollView.map { $0.convert($0.bounds, to: nil) } ?? now), w) } else { self.look(now, tries - 1) }
            }
        }
    }
    func makeNSView(context: Context) -> Spot { let s = Spot(); s.found = found; return s }
    func updateNSView(_ v: Spot, context: Context) { v.found = found }
}

/// Adding, transition, auto-advance, and what is being typed.
struct ShowFooter: View {
    @ObservedObject var model: ShowModel
    @ObservedObject var advance: AutoAdvance
    var body: some View {
        HStack(spacing: DS.Space.m) {
            IconButton("plus", "Add slide") { model.addSlide() }
            TransitionFields($model.options.transition, label: "Transition between slides", symbol: "square.on.square.dashed", look: .pill)
            Choice("Auto-advance", current: summary, symbol: "forward.end", look: .pill) {
                Button("Set auto-advance…") { model.present(.advance(model.targets())) }
                Button("Turn off for all slides") { model.setAdvance(nil, nil, loop: false) }.disabled(summary == "Manual")
            }
            if let run = advance.slide ?? advance.announcement { AdvanceClock(run: run); IconButton("pause", "Pause auto-advance") { advance.isPaused = true } }
            else if advance.isPaused { Button("Resume auto-advance") { advance.isPaused = false }.buttonStyle(.ds(.outline)) }
            Spacer(minLength: DS.Space.m)
            if !model.typed.isEmpty { HStack(spacing: DS.Space.s) { Text("Slide").foregroundStyle(DS.ink3); Text(model.typed).font(DS.digits(18)); Image(systemName: "return").foregroundStyle(DS.ink3) }.font(DS.small) }
            else if model.selection.count > 1 { Text("\(model.selection.count) selected").font(DS.small).foregroundStyle(DS.ink3) }
        }.padding(.horizontal, DS.Space.m).frame(height: 42)
    }
    private var summary: String {
        let all = Set(model.entries.map { $0.info.advance?.seconds ?? 0 })
        if all.subtracting([0]).isEmpty { return "Manual" }
        return all.count == 1 ? "Every \(all.first!.formatted(.number.precision(.fractionLength(0...1)))) s" : "Some slides"
    }
}
private struct AdvanceClock: View {
    let run: AutoAdvance.Run
    var body: some View {
        TimelineView(.periodic(from: .now, by: 0.2)) { t in
            Text("\(max(0, run.due.timeIntervalSince(t.date)).rounded(.up).formatted(.number.precision(.fractionLength(0)))) s").font(DS.small.monospacedDigit()).foregroundStyle(DS.ink2)
        }.accessibilityLabel("Next slide in")
    }
}
