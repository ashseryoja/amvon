import SwiftUI
import AppKit
import UniformTypeIdentifiers
import Core
import Render
import ProFormat

/// Ways to make a prop, the same in the panel and in the window.
struct NewPropMenu: View {
    let tools: LiveTools
    var body: some View {
        IconMenu("plus", "Add prop") {
            Button("Text", action: text)
            Menu("Shape") { ForEach(PropArt.Shape.allCases, id: \.self) { s in Button(s.title) { make(s.title, PropArt.shape(s, on: size)) } } }
            Button("Picture…", action: picture)
            Divider(); Button("From a slide…") { tools.router.isCopyingSlide = true }.disabled(tools.context.documents.current == nil)
        }
    }
    func text() { make("Text", PropArt.text("New text", on: size)) }
    func picture() { if let url = Pictures.choose(tools.context), let s = PropArt.image(url, on: size) { make(url.deletingPathExtension().lastPathComponent, s) } }
    private var size: ProSize { PropArt.canvas(tools.context) }
    private func make(_ name: String, _ s: ProSlide) { tools.router.edit(.props, tools.addProp(name, s).uuidString) }
}
@MainActor enum Pictures {
    /// Asks for a picture and copies it into the workspace, so the prop survives a tidy-up of the original folder.
    static func choose(_ c: AppContext) -> URL? {
        let p = NSOpenPanel(); p.allowedContentTypes = [.image]; p.message = "Choose a picture. PNG and PDF files keep their transparency."
        guard p.runModal() == .OK, let url = p.url else { return nil }
        return keep(url, in: c.workspace.mediaURL)
    }
    static func keep(_ url: URL, in folder: URL) -> URL {
        let url = url.standardizedFileURL, fm = FileManager.default
        guard !url.path.hasPrefix(folder.standardizedFileURL.path + "/") else { return url }
        let base = url.deletingPathExtension().lastPathComponent
        var to = folder.appendingPathComponent(url.lastPathComponent), n = 2
        while fm.fileExists(atPath: to.path) {
            if fm.contentsEqual(atPath: to.path, andPath: url.path) { return to }
            to = folder.appendingPathComponent("\(base) \(n)").appendingPathExtension(url.pathExtension); n += 1
        }
        do { try fm.copyItem(at: url, to: to); return to } catch { return url }
    }
}

struct PropsPanel: View {
    let tools: LiveTools
    @ObservedObject private var store: Store<PropSpec>
    @ObservedObject private var live: LiveState
    @ObservedObject private var settings: LiveToolsSettings
    @State private var collection: String?
    init(_ t: LiveTools) { tools = t; store = t.context.workspace.props; live = t.context.live; settings = t.settings }
    private var menu: NewPropMenu { NewPropMenu(tools: tools) }
    var body: some View {
        let names = Collections.names(store.items.map(\.collection), order: settings.config.propCollections), list = store.items.filter { collection == nil || $0.collection == collection }
        VStack(spacing: 0) {
            PanelHeader("Props") {
                if !live.props.isEmpty { IconButton("xmark.circle", "Hide all props") { tools.context.commands.run(.clear(.props)) } }
                IconMenu("ellipsis", "Prop options") { Tick("One prop at a time", settings.config.onePropAtATime) { settings.config.onePropAtATime.toggle() }; Divider(); Button("Edit props…") { tools.router.edit(.props, nil) } }
                menu
            }
            if store.items.isEmpty { EmptyState("seal", "No props yet", hint: "A logo, a lower third or a countdown that stays while slides change.") { Button("Add text") { menu.text() }.buttonStyle(.ds(.primary)); Button("Add picture…") { menu.picture() }.buttonStyle(.ds(.outline)) } }
            else {
                if names.count > 1 { Choice("Collection", current: collection ?? "All collections") { Tick("All collections", collection == nil) { collection = nil }; Divider(); ForEach(names, id: \.self) { n in Tick(n, n == collection) { collection = n } } }.padding(.horizontal, DS.Space.m) }
                ScrollView { LazyVGrid(columns: [GridItem(.adaptive(minimum: 130), spacing: DS.Space.m)], spacing: DS.Space.m) { ForEach(list) { p in
                    PropTile(tools: tools, spec: p, isLive: live.props.contains(p.id)).reorderable("prop", p.id.uuidString) { id in UUID(uuidString: id).map { store.move($0, before: p.id) } }
                } }.padding(DS.Space.m) }
            }
        }
    }
}
struct PropTile: View {
    let tools: LiveTools, spec: PropSpec, isLive: Bool
    var body: some View {
        Button { tools.context.commands.run(.prop(spec.id, on: !isLive)) } label: {
            VStack(spacing: 0) {
                SlideThumbnail(PropArt.slide(spec.slide), width: 170)
                HStack(spacing: DS.Space.s) { Text(spec.name).foregroundStyle(isLive ? DS.ink : DS.ink2).lineLimit(1); Spacer(minLength: 0) }.font(DS.small).padding(.horizontal, DS.Space.m).frame(height: 26)
            }.dsCard(live: isLive).contentShape(.rect)
        }.buttonStyle(.plain).help(isLive ? "Hide \(spec.name)" : "Show \(spec.name)").accessibilityLabel(spec.name).accessibilityValue(isLive ? "Shown" : "Hidden")
            .contextMenu {
                Button("Edit…") { tools.router.edit(.props, spec.id.uuidString) }
                if let open = tools.context.editSlide { Button("Open in slide editor") { tools.openInEditor(spec, open) } }
                Button("Duplicate") { tools.duplicate(.props, spec.id.uuidString) }
                Divider(); Button("Delete…") { tools.router.deleting = .init(section: .props, id: spec.id.uuidString) }
            }
    }
}

/// Picks a slide of the open presentation to copy.
struct SlideCopySheet: View {
    let tools: LiveTools
    @State private var background = false
    @State private var picked: String?
    var body: some View {
        let d = tools.context.documents.current, slides = d?.content.sequence() ?? [], on = tools.context.live.slide.flatMap { $0.document == d?.url ? $0.cueID : nil }
        VStack(spacing: 0) {
            PanelHeader("Copy a slide", detail: d?.content.name)
            ScrollView { LazyVGrid(columns: [GridItem(.adaptive(minimum: 150), spacing: DS.Space.m)], spacing: DS.Space.m) { ForEach(slides.indices, id: \.self) { i in
                let c = slides[i].cue
                Button { picked = c.id } label: { VStack(spacing: 0) { if let s = c.slide { SlideThumbnail(s, width: 180) }; Text("\(i + 1) · \(slides[i].group.name)").font(DS.caption).foregroundStyle(DS.ink2).lineLimit(1).frame(height: 24) }.dsCard(selected: c.id == picked, live: c.id == on && c.id != picked) }.buttonStyle(.plain)
            } }.padding(DS.Space.l) }
            Hairline()
            HStack(spacing: DS.Space.m) {
                Toggle("With its background", isOn: $background).toggleStyle(.ds).fixedSize(); Spacer()
                Button("Cancel") { tools.router.isCopyingSlide = false }.buttonStyle(.ds()).keyboardShortcut(.cancelAction)
                Button("Make prop") {
                    if let id = picked, let s = d?.content.cue(id)?.slide { tools.router.edit(.props, tools.addProp(d?.content.name ?? "Slide", PropArt.copy(s, withBackground: background)).uuidString) }
                    tools.router.isCopyingSlide = false
                }.buttonStyle(.ds(.primary)).disabled(picked == nil).keyboardShortcut(.defaultAction)
            }.padding(DS.Space.l)
        }.frame(width: 640, height: 480).background(DS.panel).foregroundStyle(DS.ink)
            .onAppear { let one = tools.context.documents.selectedCues; picked = one.count == 1 ? one.first : on }
    }
}

struct PropEditor: View {
    let tools: LiveTools
    @ObservedObject var settings: LiveToolsSettings
    @ObservedObject var timers: Store<TimerSpec>
    @ObservedObject var live: LiveState
    @Binding var spec: PropSpec
    let collections: [String]
    @State private var selected: String?
    var body: some View {
        let slide = Binding(get: { PropArt.slide(spec.slide) }, set: { spec.slide = $0.raw.encoded() })
        HStack(spacing: 0) {
            VStack(spacing: DS.Space.m) {
                PropCanvas(slide: slide, selected: $selected, isLive: live.props.contains(spec.id))
                HStack(spacing: DS.Space.xs) {
                    IconMenu("plus", "Add to this prop") {
                        Button("Text") { add(slide, PropArt.text("New text", on: slide.wrappedValue.size).elements[0]) }
                        Menu("Shape") { ForEach(PropArt.Shape.allCases, id: \.self) { s in Button(s.title) { add(slide, PropArt.shape(s, on: slide.wrappedValue.size).elements[0]) } } }
                        Button("Picture…") { if let u = Pictures.choose(tools.context), let e = PropArt.element(u, on: slide.wrappedValue.size) { add(slide, e) } }
                    }
                    if let i = index(slide.wrappedValue) {
                        IconButton("square.3.layers.3d.top.filled", "Move forward") { shift(slide, i, 1) }.disabled(i == slide.wrappedValue.elements.count - 1)
                        IconButton("square.3.layers.3d.bottom.filled", "Move back") { shift(slide, i, -1) }.disabled(i == 0)
                        IconButton("trash", "Remove from the prop") { slide.wrappedValue.elements.remove(at: i); selected = nil }
                    }
                    Spacer()
                    if let open = tools.context.editSlide { Button("Open in slide editor") { tools.openInEditor(spec, open) }.buttonStyle(.ds(.outline)) }
                    Button(live.props.contains(spec.id) ? "Hide" : "Show") { tools.context.commands.run(.prop(spec.id, on: !live.props.contains(spec.id))) }.buttonStyle(.ds(live.props.contains(spec.id) ? .live : .outline))
                }
                Spacer(minLength: 0)
            }.padding(DS.Space.xl)
            Hairline(vertical: true)
            ScrollView {
                VStack(alignment: .leading, spacing: DS.Space.m) {
                    if !slide.wrappedValue.elements.isEmpty {
                        Choice("What to change", current: index(slide.wrappedValue).map { title(slide.wrappedValue.elements[$0]) } ?? "Whole prop") {
                            Tick("Whole prop", index(slide.wrappedValue) == nil) { selected = nil }; Divider()
                            ForEach(slide.wrappedValue.elements) { e in Tick(title(e), selected == e.id) { selected = e.id } }
                        }
                    }
                    if let i = index(slide.wrappedValue) {
                        ElementFields(tools: tools, timers: timers.items, size: slide.wrappedValue.size, element: Binding(get: { let l = slide.wrappedValue.elements; return l.indices.contains(i) ? l[i] : ProElement(name: "", frame: ProRect(0, 0, 1, 1)) }, set: { if slide.wrappedValue.elements.indices.contains(i) { slide.wrappedValue.elements[i] = $0 } }))
                    } else {
                        SectionLabel("Prop")
                        TextField("Name", text: $spec.name).dsField()
                        CollectionChoice(collection: $spec.collection, known: collections)
                        SectionLabel("Transition").padding(.top, DS.Space.m)
                        TransitionFields(transition: $spec.transition)
                        OptionalLength("Hide by itself", $spec.autoClearAfter)
                    }
                }.padding(DS.Space.l)
            }.frame(width: 272)
        }.id(spec.id).onChange(of: spec.id, initial: true) { let l = PropArt.slide(spec.slide).elements; selected = l.count == 1 ? l[0].id : nil }
    }
    private func title(_ e: ProElement) -> String {
        let t = e.rtf == nil ? "" : RichText.plain(e).trimmingCharacters(in: .whitespacesAndNewlines)
        if !t.isEmpty { return String(t.prefix(40)) }
        return e.name.isEmpty ? (e.fillMedia != nil ? "Picture" : "Shape") : e.name
    }
    private func index(_ s: ProSlide) -> Int? { selected.flatMap { id in s.elements.firstIndex { $0.id == id } } }
    private func add(_ s: Binding<ProSlide>, _ e: ProElement) { s.wrappedValue.elements.append(e); selected = e.id }
    private func shift(_ s: Binding<ProSlide>, _ i: Int, _ d: Int) { var l = s.wrappedValue.elements; guard l.indices.contains(i + d) else { return }; l.swapAt(i, i + d); s.wrappedValue.elements = l }
}

/// The prop as the audience sees it, with boxes that can be moved and resized.
struct PropCanvas: View {
    @Binding var slide: ProSlide
    @Binding var selected: String?
    let isLive: Bool
    @State private var start: (at: CGPoint, frame: ProRect)?
    var body: some View {
        let size = slide.size
        GeometryReader { g in
            let k = g.size.width / max(size.width, 1)
            ZStack(alignment: .topLeading) {
                Color.clear.contentShape(.rect).onTapGesture { selected = nil }
                SlideThumbnail(slide, width: 640).allowsHitTesting(false)
                ForEach(slide.elements) { e in
                    let f = e.frame, on = e.id == selected
                    Rectangle().fill(.white.opacity(0.001)).overlay { Rectangle().strokeBorder(on ? .white : DS.line2, style: StrokeStyle(lineWidth: on ? 1.5 : 1, dash: on ? [] : [3, 3])) }
                        .overlay(alignment: .bottomTrailing) { if on { Circle().fill(.white).frame(width: 11, height: 11).offset(x: 5, y: 5).gesture(drag(e, k, resizes: true)).accessibilityLabel("Resize") } }
                        .frame(width: max(4, f.width * k), height: max(4, f.height * k)).rotationEffect(.degrees(e.rotation)).offset(x: f.x * k, y: f.y * k)
                        .onTapGesture { selected = e.id }
                        .gesture(drag(e, k, resizes: false))
                        .accessibilityElement(children: .ignore).accessibilityLabel(e.name).accessibilityAddTraits(on ? [.isButton, .isSelected] : .isButton).accessibilityAction { selected = e.id }
                }
            }
        }.aspectRatio(size.width / max(size.height, 1), contentMode: .fit).dsCard(live: isLive)
    }
    private func drag(_ e: ProElement, _ k: Double, resizes: Bool) -> some Gesture {
        DragGesture(minimumDistance: 2, coordinateSpace: .global).onChanged { v in
            selected = e.id
            // A drag that was cut short never ends, so a new starting point means a new drag.
            let from = start.flatMap { $0.at == v.startLocation ? $0.frame : nil } ?? e.frame; start = (v.startLocation, from)
            guard let i = slide.elements.firstIndex(where: { $0.id == e.id }) else { return }
            slide.elements[i].frame = Self.dragged(from, by: CGSize(width: v.translation.width / k, height: v.translation.height / k), resizes: resizes, on: slide.size)
        }.onEnded { _ in start = nil }
    }
    /// Where a drag leaves an element, in whole points of the slide. Edges and the centre of the screen pull a little.
    static func dragged(_ f: ProRect, by d: CGSize, resizes: Bool, on s: ProSize) -> ProRect {
        func snap(_ v: Double, _ length: Double, _ full: Double) -> Double { [0, (full - length) / 2, full - length].first { abs($0 - v) < full * 0.01 } ?? v }
        if resizes { return ProRect(f.x, f.y, max(20, f.width + d.width).rounded(), max(20, f.height + d.height).rounded()) }
        return ProRect(snap(f.x + d.width, f.width, s.width).rounded(), snap(f.y + d.height, f.height, s.height).rounded(), f.width, f.height)
    }
}

struct ElementFields: View {
    let tools: LiveTools, timers: [TimerSpec], size: ProSize
    @Binding var element: ProElement
    var body: some View {
        if element.rtf != nil { text } else if element.fillMedia != nil { picture } else { shape }
        SectionLabel("Place").padding(.top, DS.Space.m)
        HStack(alignment: .top, spacing: DS.Space.l) {
            Grid(horizontalSpacing: 2, verticalSpacing: 2) { ForEach(0..<3, id: \.self) { y in GridRow { ForEach(0..<3, id: \.self) { x in
                let s = PropArt.Spot.allCases[y * 3 + x]
                Button { element = PropArt.place(element, s, on: size) } label: { RoundedRectangle(cornerRadius: 3).fill(PropArt.place(element, s, on: size).frame == element.frame ? .white : DS.raised).frame(width: 24, height: 16) }.buttonStyle(.plain).help(s.title).accessibilityLabel(s.title)
            } } } }
            Grid(horizontalSpacing: DS.Space.s, verticalSpacing: DS.Space.s) {
                GridRow { number("X", \.x); number("Y", \.y) }
                GridRow { number("W", \.width); number("H", \.height) }
            }
        }
        Field("Opacity") { SlimSlider("Opacity", value: $element.opacity).frame(width: 130) }
    }
    private func number(_ t: String, _ k: WritableKeyPath<ProRect, Double>) -> some View {
        HStack(spacing: DS.Space.xs) { Text(t).font(DS.caption).foregroundStyle(DS.ink3).frame(width: 12); NumberField(["X": "Left", "Y": "Top", "W": "Width", "H": "Height"][t] ?? t, $element.frame[dynamicMember: k], width: 56, decimals: 0) }
    }
    @ViewBuilder private var text: some View {
        let st = PropArt.style(element), link = PropArt.link(element, timers: timers)
        SectionLabel("Text")
        Choice("Shows", current: { switch link { case .none: "Typed text"; case .clock: "Clock"; case .timer(let id): "Timer: \(timers.first { $0.id == id }?.name ?? "")"; case .other: "Other live text" } }()) {
            Tick("Typed text", link == .none) { PropArt.setLink(&element, .none, timers: timers) }; Tick("Clock", link == .clock) { PropArt.setLink(&element, .clock, timers: timers); PropArt.setText(&element, "10:00") }
            if !timers.isEmpty { Divider() }
            ForEach(timers) { t in Tick("Timer: \(t.name)", link == .timer(t.id)) { PropArt.setLink(&element, .timer(t.id), timers: timers); PropArt.setText(&element, "5:00") } }
        }
        if link == .none { TextField("Text", text: Binding(get: { RichText.plain(element) }, set: { PropArt.setText(&element, $0) }), axis: .vertical).lineLimit(2...5).padding(.vertical, DS.Space.s).dsField() }
        HStack(spacing: DS.Space.s) {
            Choice("Font", current: st.family) { ForEach(NSFontManager.shared.availableFontFamilies, id: \.self) { f in Tick(f, f == st.family) { PropArt.setFont(&element, family: f) } } }
            NumberField("Size", Binding(get: { st.size }, set: { PropArt.setFont(&element, size: $0) }), in: 1...1000, width: 54)
        }
        HStack(spacing: DS.Space.s) {
            Segments(Binding(get: { st.alignment }, set: { PropArt.setAlignment(&element, $0) }), [.init(.left, "Left", symbol: "text.alignleft"), .init(.center, "Centre", symbol: "text.aligncenter"), .init(.right, "Right", symbol: "text.alignright")], iconsOnly: true)
            IconButton("bold", "Bold", active: st.bold) { PropArt.setFont(&element, bold: !st.bold) }
            Spacer(minLength: 0); ColorDot("Text colour", Binding(get: { st.color }, set: { PropArt.setColor(&element, $0) }))
        }
        Toggle("Shrink to fit", isOn: Binding(get: { element.textScaling == .fontDown }, set: { element.textScaling = $0 ? .fontDown : .none })).toggleStyle(.ds)
        Toggle("Shadow", isOn: $element.textShadowEnabled).toggleStyle(.ds)
        fill("Bar behind the text")
    }
    @ViewBuilder private var shape: some View {
        SectionLabel("Shape")
        if let k = PropArt.shapeKind(element) { Segments(Binding(get: { k }, set: { PropArt.setShape(&element, $0) }), PropArt.Shape.allCases.map { .init($0, $0.title, symbol: $0.symbol) }, iconsOnly: true) }
        fill("Fill")
        Field("Outline") {
            HStack(spacing: DS.Space.m) {
                if element.strokeEnabled { NumberField("Outline width", $element.strokeWidth, in: 0...200, width: 48); ColorDot("Outline colour", $element.strokeColor) }
                Switch("Outline", $element.strokeEnabled)
            }
        }
    }
    @ViewBuilder private var picture: some View {
        SectionLabel("Picture")
        HStack { Text(element.fillMedia?.url?.lastPathComponent ?? "").font(DS.small).foregroundStyle(DS.ink2).lineLimit(1).truncationMode(.middle); Spacer(minLength: DS.Space.s)
            Button("Replace…") { if let u = Pictures.choose(tools.context), let m = PropArt.element(u, on: size)?.fillMedia { element.fillMedia = m } }.buttonStyle(.ds(.outline)) }
        if tools.context.resolve(element.fillMedia?.url) == nil { Label("The file is missing", systemImage: "exclamationmark.triangle").font(DS.small).foregroundStyle(DS.warn) }
    }
    private func fill(_ title: String) -> some View {
        Field(title) {
            HStack(spacing: DS.Space.m) {
                if element.fillEnabled { ColorDot("\(title) colour", Binding(get: { element.fillColor ?? .white }, set: { element.fillColor = $0 })) }
                Switch(title, $element.fillEnabled)
            }
        }
    }
}
private extension Binding where Value == ProRect {
    subscript(dynamicMember k: WritableKeyPath<ProRect, Double>) -> Binding<Double> { Binding<Double>(get: { wrappedValue[keyPath: k] }, set: { wrappedValue[keyPath: k] = $0 }) }
}
