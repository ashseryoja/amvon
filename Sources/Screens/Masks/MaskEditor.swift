import SwiftUI
import UniformTypeIdentifiers
import Core
import ProFormat
import Render

/// One mask: its parts over a stand-in for the picture, and beside them the fields of the chosen part.
struct MaskEditor: View {
    let model: ScreensModel
    @ObservedObject var looks: LookController
    let mask: MaskSpec
    @State private var element: String?
    private var slide: Binding<ProSlide> { Binding { MaskArt.slide(model.masks[mask.id] ?? mask) } set: { s in model.masks.change(mask.id) { $0.slide = s.raw.encoded() } } }

    var body: some View {
        let s = slide.wrappedValue, m = mask
        HStack(spacing: 0) {
            VStack(spacing: DS.Space.m) {
                HStack(spacing: DS.Space.s) {
                    NameField("Name", m.name, width: 200) { model.masks.rename(m.id, $0) }
                    Spacer()
                    IconMenu("plus", "Add to this mask") {
                        Section("Cover") { ForEach(MaskArt.Shape.allCases) { k in Button(k.title) { insert(MaskArt.cover(k, frame: middle(s.size))) } } }
                        Section("Opening") { ForEach(MaskArt.Shape.allCases) { k in Button(k.title) { insert(MaskArt.opening(k, frame: middle(s.size), canvas: s.size)) } } }
                        Divider(); Button("Picture…") { choosePicture() }
                    }
                    if let open = model.context.editSlide { Button("Open in slide editor") { open(m.name, slide.wrappedValue) { slide.wrappedValue = $0 } }.buttonStyle(.ds(.outline)) }
                    IconMenu("ellipsis", "More") { ItemMenu(model.masks, m, duplicate: { model.mask = model.masks.duplicate($0) }, delete: model.delete) }
                }
                BoxCanvas(size: s.size, items: s.elements.map { .init(id: $0.id, name: $0.name, frame: $0.frame, turn: $0.rotation) }, selected: $element,
                          change: { id, f in change(id) { MaskArt.resize(&$0, to: f, canvas: slide.wrappedValue.size) } }, remove: remove) { MaskPicture(slide: s) }
                Text(s.elements.isEmpty ? "Add a cover or an opening." : "The stripes stand for the picture. Black is hidden from the audience.").font(DS.small).foregroundStyle(DS.ink3).frame(maxWidth: .infinity, alignment: .leading)
                Spacer(minLength: 0)
            }.padding(DS.Space.xl)
            Hairline(vertical: true)
            ScrollView { VStack(alignment: .leading, spacing: DS.Space.m) {
                if let e = s.elements.first(where: { $0.id == element }) { fields(e).id(e.id) }
                else {
                    SectionLabel("Used on")
                    ForEach(model.context.workspace.screens.items.filter { !$0.isStage }) { x in
                        let on = looks.current.screen(x.id).mask == m.id
                        Toggle(x.name, isOn: Binding(get: { on }, set: { v in model.undo.step { looks.editLive { l in var y = l.screen(x.id); y.mask = v ? m.id : nil; l.screens[x.id] = y } } })).toggleStyle(.ds)
                    }
                    Text("This changes the Look in use, “\(looks.current.name)”.").font(DS.caption).foregroundStyle(DS.ink3)
                    if !s.elements.isEmpty { SectionLabel("Parts").padding(.top, DS.Space.m); ForEach(s.elements.reversed()) { e in SideRow(e.name, selected: false) { element = e.id } } }
                }
            }.padding(DS.Space.l) }.frame(width: 252)
        }
    }
    private func middle(_ s: ProSize) -> ProRect { ProRect((s.width * 0.3).rounded(), (s.height * 0.25).rounded(), (s.width * 0.4).rounded(), (s.height * 0.5).rounded()) }
    private func insert(_ e: ProElement) { model.undo.step { slide.wrappedValue.elements.append(e) }; element = e.id }
    private func remove(_ id: String) {
        let name = slide.wrappedValue.elements.first { $0.id == id }?.name ?? ""
        model.undo.step { slide.wrappedValue.elements.removeAll { $0.id == id } }; if element == id { element = nil }
        model.context.postUndoable("Removed “\(name)”.", by: model.undo)
    }
    private func change(_ id: String, _ f: (inout ProElement) -> Void) { var l = slide.wrappedValue.elements; guard let i = l.firstIndex(where: { $0.id == id }) else { return }; f(&l[i]); slide.wrappedValue.elements = l }
    private func field<T>(_ e: ProElement, _ get: @escaping (ProElement) -> T, _ set: @escaping (inout ProElement, T) -> Void) -> Binding<T> {
        Binding(get: { get(slide.wrappedValue.elements.first { $0.id == e.id } ?? e) }, set: { v in change(e.id) { set(&$0, v) } })
    }
    @ViewBuilder private func fields(_ e: ProElement) -> some View {
        let hole = MaskArt.openingShape(e), size = slide.wrappedValue.size
        Group {
            SectionLabel(e.fillMedia != nil ? "Picture" : hole != nil ? "Opening" : "Cover")
            if e.fillMedia == nil {
                if let shape = hole ?? MaskArt.Shape.allCases.first(where: { $0.pro.code == e.shape.code }) {
                    Segments(Binding(get: { shape }, set: { k in change(e.id) { if hole != nil { $0.name = MaskArt.opening + k.title; MaskArt.fitOpening(&$0, canvas: size) } else { $0.setShape(k.pro); $0.name = k.title } } }), MaskArt.Shape.allCases.map { .init($0, $0.title, symbol: $0.symbol) }, iconsOnly: true)
                }
                Field("Colour") { ColorDot("Colour", field(e, { $0.fillColor ?? .black }, { $0.fillColor = $1 })) }
            } else {
                Text("Transparent parts of the picture show the screen.").font(DS.caption).foregroundStyle(DS.ink3).fixedSize(horizontal: false, vertical: true)
                if model.context.resolve(e.fillMedia?.url) == nil { Notice("The file is missing") }
            }
            Field("Opacity") { SlimSlider("Opacity", value: field(e, { $0.opacity }, { $0.opacity = $1 })).frame(width: 120) }
            if hole == nil { Field("Soft edge") { SlimSlider("Soft edge", value: field(e, { $0.feather.isEnabled ? $0.feather.radius : 0 }, { $0.feather = ProFeather(isEnabled: $1 > 0.005, style: .center, radius: max($1, 0.005)) })).frame(width: 120) } }
            Field("Turn") { NumberField("Degrees", field(e, { $0.rotation }, { $0.rotation = $1 }), in: -360...360, width: 62) }
            SectionLabel("Place").padding(.top, DS.Space.m)
            PlaceFields(frame: field(e, { $0.frame }, { MaskArt.resize(&$0, to: $1, canvas: size) }))
            Button("Cover the whole screen") { change(e.id) { MaskArt.resize(&$0, to: ProRect(0, 0, size.width, size.height), canvas: size) } }.buttonStyle(.ds(.outline))
            HStack(spacing: DS.Space.xs) {
                IconButton("square.3.layers.3d.top.filled", "Bring forward") { shift(e.id, 1) }.disabled(e.id == slide.wrappedValue.elements.last?.id); IconButton("square.3.layers.3d.bottom.filled", "Send back") { shift(e.id, -1) }.disabled(e.id == slide.wrappedValue.elements.first?.id)
                IconButton("trash", "Remove") { remove(e.id) }
            }
        }
    }
    private func shift(_ id: String, _ d: Int) { model.undo.step { slide.wrappedValue.elements.move(id, by: d) } }
    private func choosePicture() {
        guard let url = MediaItem.choose([.image], message: "Choose a picture with transparent parts, for example a PNG.").first, let home = model.context.take(url) else { return }
        if let e = MaskArt.picture(home, canvas: slide.wrappedValue.size) { insert(e) } else { model.context.ui.notices.post("“\(url.lastPathComponent)” is not a picture Amvon can show.") }
    }
}

/// The mask over a striped stand-in for the picture behind it.
struct MaskPicture: View {
    let slide: ProSlide
    @State private var image: CGImage?
    @Environment(\.mediaFinder) private var find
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
                let s = slide, w = max(1, g.size.width * 2), find = find
                let r = await Task.detached(priority: .userInitiated) { var d = SlideRenderer(); d.drawsBackground = false; d.image = { ImageCache.shared.image(find($0.url), from: $0.start) }; return d.image(s, pixels: CGSize(width: w, height: w * s.size.height / max(s.size.width, 1))) }.value
                if !Task.isCancelled { image = r }
            }
        }
    }
    private struct Key: Equatable { let raw: WireMessage; let width: Int }
}
