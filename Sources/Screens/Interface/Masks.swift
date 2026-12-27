import AppKit
import SwiftUI
import UniformTypeIdentifiers
import Core
import ProFormat
import Render

/// Building blocks of masks. A mask is a slide drawn over everything, usually black shapes.
enum MaskArt {
    enum Shape: String, CaseIterable, Identifiable { case rectangle, rounded, ellipse, triangle
        var id: String { rawValue }
        var title: String { switch self { case .rectangle: "Rectangle"; case .rounded: "Rounded rectangle"; case .ellipse: "Ellipse"; case .triangle: "Triangle" } }
        var symbol: String { switch self { case .rectangle: "rectangle"; case .rounded: "rectangle.roundedtop"; case .ellipse: "circle"; case .triangle: "triangle" } }
        var pro: ProShape { switch self { case .rectangle: .rectangle; case .rounded: .rounded(0.2); case .ellipse: .ellipse; case .triangle: .triangle } }
    }
    static func slide(_ m: MaskSpec) -> ProSlide { (try? WireMessage(data: m.slide)).map(ProSlide.init(raw:)) ?? ProSlide(size: ProSize(1920, 1080)) }
    static func empty(_ size: ProSize) -> ProSlide { var s = ProSlide(size: size); s.drawsBackground = false; return s }

    static func cover(_ shape: Shape, frame: ProRect) -> ProElement {
        var e = ProElement(name: shape.title, frame: frame)
        e.setShape(shape.pro); e.fillEnabled = true; e.fillColor = .black
        return e
    }
    static let opening = "Opening: "
    /// Black everywhere except inside the shape. The box of the object is the opening, so it moves and resizes like any other.
    static func opening(_ shape: Shape, frame: ProRect, canvas: ProSize) -> ProElement {
        var e = ProElement(name: opening + shape.title, frame: frame)
        e.fillEnabled = true; e.fillColor = .black
        fitOpening(&e, canvas: canvas)
        return e
    }
    static func openingShape(_ e: ProElement) -> Shape? { e.name.hasPrefix(opening) ? Shape.allCases.first { opening + $0.title == e.name } : nil }
    /// One line around the canvas and, against it, around the hole. It is worked out again after each resize.
    static func fitOpening(_ e: inout ProElement, canvas: ProSize) {
        guard let s = openingShape(e), let hole = s.pro.points(width: e.frame.width, height: e.frame.height), let first = hole.first else { return }
        let f = e.frame, w = max(f.width, 1), h = max(f.height, 1), far = 1.0 // a whole canvas of spare room on each side, for moving
        let x0 = (-far * canvas.width - f.x) / w, x1 = ((1 + far) * canvas.width - f.x) / w, y0 = (-far * canvas.height - f.y) / h, y1 = ((1 + far) * canvas.height - f.y) / h
        func p(_ x: Double, _ y: Double) -> ProPathPoint { ProPathPoint(x: x, y: y, inX: x, inY: y, outX: x, outY: y) }
        // Counterclockwise outside, clockwise inside: the middle stays empty. The bridge between them has no width.
        var ring = hole; ring[0].inX = first.x; ring[0].inY = first.y
        var end = first; end.outX = first.x; end.outY = first.y
        let gate = p(first.x, y0)
        e.setPath([gate, p(x0, y0), p(x0, y1), p(x1, y1), p(x1, y0), gate] + ring + [end], closed: true)
    }
    static func resize(_ e: inout ProElement, to f: ProRect, canvas: ProSize) { if openingShape(e) != nil { e.frame = f; fitOpening(&e, canvas: canvas) } else { e.setFrame(f) } }

    static func picture(_ url: URL, canvas: ProSize) -> ProElement? {
        guard let i = ImageCache.shared.image(url) else { return nil }
        let k = min(canvas.width / Double(i.width), canvas.height / Double(i.height)), w = Double(i.width) * k, h = Double(i.height) * k
        var e = ProElement(name: url.deletingPathExtension().lastPathComponent, frame: ProRect(((canvas.width - w) / 2).rounded(), ((canvas.height - h) / 2).rounded(), w.rounded(), h.rounded()))
        e.fillEnabled = true; e.fillMedia = ProMedia(url: url, content: .image, size: ProSize(Double(i.width), Double(i.height)))
        return e
    }
    static func starters(_ s: ProSize) -> [(String, () -> [ProElement])] {
        let w = s.width, h = s.height, side = min(w, h) * 0.9
        return [("Round opening", { [opening(.ellipse, frame: ProRect(((w - side) / 2).rounded(), ((h - side) / 2).rounded(), side.rounded(), side.rounded()), canvas: s)] }),
                ("Frame", { [opening(.rounded, frame: ProRect((w * 0.05).rounded(), (h * 0.05).rounded(), (w * 0.9).rounded(), (h * 0.9).rounded()), canvas: s)] }),
                ("Left half only", { [cover(.rectangle, frame: ProRect(w / 2, 0, w / 2, h))] }), ("Right half only", { [cover(.rectangle, frame: ProRect(0, 0, w / 2, h))] }),
                ("Wide picture, black bars", { let b = ((h - w / 2.39) / 2).rounded(); return b > 0 ? [cover(.rectangle, frame: ProRect(0, 0, w, b)), cover(.rectangle, frame: ProRect(0, h - b, w, b))] : [] })]
    }
}

struct MasksView: View {
    @ObservedObject var model: ScreensModel
    @ObservedObject private var store: Store<MaskSpec>
    @ObservedObject private var looks: LookController
    @State private var element: String?
    @State private var deleting: MaskSpec?
    init(model m: ScreensModel) { model = m; store = m.context.workspace.masks; looks = m.looks }
    private var selected: MaskSpec? { store[id: model.mask ?? UUID()] ?? store.items.first }
    private var canvas: ProSize { model.context.workspace.screens.items.first { !$0.isStage }?.size ?? ProSize(1920, 1080) }

    var body: some View {
        HStack(spacing: 0) {
            SideList("Masks") { addMenu } rows: {
                ForEach(store.items) { m in
                    let used = looks.presets.contains { $0.screens.values.contains { $0.mask == m.id } } || looks.current.screens.values.contains { $0.mask == m.id }
                    SideRow(m.name, selected: m.id == selected?.id) { model.mask = m.id; element = nil } trailing: { if used { Image(systemName: "square.3.layers.3d").font(DS.caption).foregroundStyle(DS.ink3).help("Used in a Look") } }
                        .contextMenu { Button("Duplicate") { duplicate(m) }; Divider(); Button("Delete…") { deleting = m } }
                }
            }
            Hairline(vertical: true)
            if let m = selected { editor(m, Binding(get: { MaskArt.slide(store[id: m.id] ?? m) }, set: { s in if let i = store.items.firstIndex(where: { $0.id == m.id }) { store.items[i].slide = s.raw.encoded() } })).id(m.id) }
            else { EmptyState("circle.dashed", "No masks yet", hint: "A mask covers parts of a screen, for a round wall, a frame or half a projector.") { Button("Round opening") { add("Round opening", MaskArt.starters(canvas)[0].1()) }.buttonStyle(.ds(.primary)); Button("Empty mask") { add("Mask", []) }.buttonStyle(.ds(.outline)) } }
        }
        .alert("Delete “\(deleting?.name ?? "")”?", isPresented: Binding(get: { deleting != nil }, set: { if !$0 { deleting = nil } })) {
            Button("Cancel", role: .cancel) {}; Button("Delete", role: .destructive) { if let d = deleting { store.items.removeAll { $0.id == d.id }; element = nil } }
        } message: { Text("Screens that use it are no longer covered. This cannot be undone.") }
    }
    private var addMenu: some View { IconMenu("plus", "Add a mask") { Button("Empty") { add("Mask", []) }; Divider(); ForEach(MaskArt.starters(canvas), id: \.0) { s in Button(s.0) { add(s.0, s.1()) } } } }
    private func add(_ name: String, _ e: [ProElement]) { var s = MaskArt.empty(canvas); s.elements = e; let m = MaskSpec(name: model.free(name, store.items.map(\.name)), slide: s.raw.encoded()); store.items.append(m); model.mask = m.id; element = nil }
    private func duplicate(_ m: MaskSpec) { var c = m; c.id = UUID(); c.name = model.free(m.name + " copy", store.items.map(\.name)); store.items.append(c); model.mask = c.id }

    private func editor(_ m: MaskSpec, _ slide: Binding<ProSlide>) -> some View {
        let s = slide.wrappedValue
        return HStack(spacing: 0) {
            VStack(spacing: DS.Space.m) {
                HStack(spacing: DS.Space.s) {
                    NameField("Name", m.name) { n in if let i = store.items.firstIndex(where: { $0.id == m.id }) { store.items[i].name = n } }.frame(width: 200)
                    Spacer()
                    IconMenu("plus", "Add to this mask") {
                        Section("Cover") { ForEach(MaskArt.Shape.allCases) { k in Button(k.title) { insert(slide, MaskArt.cover(k, frame: middle(s.size))) } } }
                        Section("Opening") { ForEach(MaskArt.Shape.allCases) { k in Button(k.title) { insert(slide, MaskArt.opening(k, frame: middle(s.size), canvas: s.size)) } } }
                        Divider(); Button("Picture…") { choosePicture(slide) }
                    }
                    if let open = model.context.editSlide { Button("Open in slide editor") { open(m.name, slide.wrappedValue) { slide.wrappedValue = $0 } }.buttonStyle(.ds(.outline)) }
                }
                BoxCanvas(size: s.size, items: s.elements.map { .init(id: $0.id, name: $0.name, frame: $0.frame, note: nil) }, selected: $element,
                          change: { id, f in change(slide, id) { MaskArt.resize(&$0, to: f, canvas: slide.wrappedValue.size) } }, remove: { id in slide.wrappedValue.elements.removeAll { $0.id == id } }) { MaskPicture(slide: s) }
                Text(s.elements.isEmpty ? "Add a cover or an opening." : "The stripes stand for the picture. Black is hidden from the audience.").font(DS.small).foregroundStyle(DS.ink3).frame(maxWidth: .infinity, alignment: .leading)
                Spacer(minLength: 0)
            }.padding(DS.Space.xl)
            Hairline(vertical: true)
            ScrollView { VStack(alignment: .leading, spacing: DS.Space.m) {
                if let e = s.elements.first(where: { $0.id == element }) { fields(e, slide) }
                else {
                    SectionLabel("Used on")
                    ForEach(model.context.workspace.screens.items.filter { !$0.isStage }) { x in
                        let on = looks.current.screen(x.id).mask == m.id
                        Toggle(x.name, isOn: Binding(get: { on }, set: { v in looks.editLive { l in var y = l.screen(x.id); y.mask = v ? m.id : nil; l.screens[x.id] = y } })).toggleStyle(.ds)
                    }
                    Text("This changes the Look in use, “\(looks.current.name)”.").font(DS.caption).foregroundStyle(DS.ink3)
                    if !s.elements.isEmpty { SectionLabel("Parts").padding(.top, DS.Space.m); ForEach(s.elements.reversed()) { e in SideRow(e.name, selected: false) { element = e.id } } }
                }
            }.padding(DS.Space.l) }.frame(width: 252)
        }
    }
    private func middle(_ s: ProSize) -> ProRect { ProRect((s.width * 0.3).rounded(), (s.height * 0.25).rounded(), (s.width * 0.4).rounded(), (s.height * 0.5).rounded()) }
    private func insert(_ s: Binding<ProSlide>, _ e: ProElement) { s.wrappedValue.elements.append(e); element = e.id }
    private func change(_ s: Binding<ProSlide>, _ id: String, _ f: (inout ProElement) -> Void) { var l = s.wrappedValue.elements; guard let i = l.firstIndex(where: { $0.id == id }) else { return }; f(&l[i]); s.wrappedValue.elements = l }
    private func field<T>(_ e: ProElement, _ slide: Binding<ProSlide>, _ get: @escaping (ProElement) -> T, _ set: @escaping (inout ProElement, T) -> Void) -> Binding<T> {
        Binding(get: { get(slide.wrappedValue.elements.first { $0.id == e.id } ?? e) }, set: { v in change(slide, e.id) { set(&$0, v) } })
    }
    @ViewBuilder private func fields(_ e: ProElement, _ slide: Binding<ProSlide>) -> some View {
        let hole = MaskArt.openingShape(e), size = slide.wrappedValue.size
        Group {
            SectionLabel(e.fillMedia != nil ? "Picture" : hole != nil ? "Opening" : "Cover")
            if e.fillMedia == nil {
                if let shape = hole ?? MaskArt.Shape.allCases.first(where: { $0.pro.code == e.shape.code }) {
                    Segments(Binding(get: { shape }, set: { k in change(slide, e.id) { if hole != nil { $0.name = MaskArt.opening + k.title; MaskArt.fitOpening(&$0, canvas: size) } else { $0.setShape(k.pro); $0.name = k.title } } }), MaskArt.Shape.allCases.map { .init($0, $0.title, symbol: $0.symbol) }, iconsOnly: true)
                }
                Field("Colour") { ColorDot("Colour", field(e, slide, { $0.fillColor ?? .black }, { $0.fillColor = $1 })) }
            } else {
                Text("Transparent parts of the picture show the screen.").font(DS.caption).foregroundStyle(DS.ink3).fixedSize(horizontal: false, vertical: true)
                if model.context.resolve(e.fillMedia?.url) == nil { Notice("The file is missing") }
            }
            Field("Opacity") { SlimSlider("Opacity", value: field(e, slide, { $0.opacity }, { $0.opacity = $1 })).frame(width: 120) }
            if hole == nil { Field("Soft edge") { SlimSlider("Soft edge", value: field(e, slide, { $0.feather.isEnabled ? $0.feather.radius : 0 }, { $0.feather = ProFeather(isEnabled: $1 > 0.005, style: .center, radius: max($1, 0.005)) })).frame(width: 120) } }
            Field("Turn") { NumberField("Degrees", field(e, slide, { $0.rotation }, { $0.rotation = $1 }), in: -360...360, width: 56) }
            SectionLabel("Place").padding(.top, DS.Space.m)
            PlaceFields(frame: field(e, slide, { $0.frame }, { MaskArt.resize(&$0, to: $1, canvas: size) }))
            Button("Cover the whole screen") { change(slide, e.id) { MaskArt.resize(&$0, to: ProRect(0, 0, size.width, size.height), canvas: size) } }.buttonStyle(.ds(.outline))
            HStack(spacing: DS.Space.xs) {
                IconButton("square.3.layers.3d.top.filled", "Bring forward") { shift(slide, e.id, 1) }.disabled(e.id == slide.wrappedValue.elements.last?.id); IconButton("square.3.layers.3d.bottom.filled", "Send back") { shift(slide, e.id, -1) }.disabled(e.id == slide.wrappedValue.elements.first?.id)
                IconButton("trash", "Remove") { slide.wrappedValue.elements.removeAll { $0.id == e.id }; element = nil }
            }
        }
    }
    private func shift(_ s: Binding<ProSlide>, _ id: String, _ d: Int) { var l = s.wrappedValue.elements; guard let i = l.firstIndex(where: { $0.id == id }), l.indices.contains(i + d) else { return }; l.swapAt(i, i + d); s.wrappedValue.elements = l }
    private func choosePicture(_ s: Binding<ProSlide>) {
        let p = NSOpenPanel(); p.allowedContentTypes = [.image]; p.message = "Choose a picture with transparent parts, for example a PNG."
        guard p.runModal() == .OK, let url = p.url else { return }
        if let e = MaskArt.picture(MaskFiles.keep(url, in: model.context.workspace.mediaURL), canvas: s.wrappedValue.size) { insert(s, e) }
    }
}
enum MaskFiles {
    /// Copies a picture into the workspace, so the mask survives a tidy-up of the original folder.
    static func keep(_ url: URL, in folder: URL) -> URL {
        let url = url.standardizedFileURL, fm = FileManager.default
        guard !url.path.hasPrefix(folder.standardizedFileURL.path + "/") else { return url }
        var to = folder.appendingPathComponent(url.lastPathComponent), n = 2
        while fm.fileExists(atPath: to.path) {
            if fm.contentsEqual(atPath: to.path, andPath: url.path) { return to }
            to = folder.appendingPathComponent("\(url.deletingPathExtension().lastPathComponent) \(n)").appendingPathExtension(url.pathExtension); n += 1
        }
        do { try fm.copyItem(at: url, to: to); return to } catch { return url }
    }
}
/// The mask over a striped stand-in for the picture behind it.
private struct MaskPicture: View {
    let slide: ProSlide
    @State private var image: CGImage?
    var body: some View {
        GeometryReader { g in
            ZStack {
                Canvas { c, size in
                    c.fill(Path(CGRect(origin: .zero, size: size)), with: .color(DS.ink4)); var p = Path(); let step = 14.0
                    for x in stride(from: -size.height, to: size.width, by: step) { p.move(to: CGPoint(x: x, y: size.height)); p.addLine(to: CGPoint(x: x + size.height, y: 0)) }
                    c.stroke(p, with: .color(DS.line3), lineWidth: 4)
                }
                if let image { Image(decorative: image, scale: 2).resizable() }
            }.task(id: Key(raw: slide.raw, width: Int(g.size.width))) {
                let s = slide, w = max(1, g.size.width * 2)
                let r = await Task.detached(priority: .userInitiated) { var d = SlideRenderer(); d.drawsBackground = false; return d.image(s, pixels: CGSize(width: w, height: w * s.size.height / max(s.size.width, 1))) }.value
                if !Task.isCancelled { image = r }
            }
        }
    }
    private struct Key: Equatable { let raw: WireMessage; let width: Int }
}
