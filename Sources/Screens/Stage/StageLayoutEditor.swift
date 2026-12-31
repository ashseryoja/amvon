import AppKit
import SwiftUI
import Core
import ProFormat
import Render

/// One layout: its boxes over what they show right now, and beside them the fields of the chosen box.
struct StageLayoutEditor: View {
    let model: ScreensModel
    @ObservedObject var screens: Store<ScreenSpec>
    @ObservedObject var live: LiveState
    @Binding var layout: StageLayoutSpec
    @State private var box: UUID?
    private var ws: Workspace { model.context.workspace }

    var body: some View {
        let l = layout, values = StageValues(model.context)
        HStack(spacing: 0) {
            VStack(spacing: DS.Space.m) {
                HStack(spacing: DS.Space.s) {
                    NameField("Name", l.name, width: 200) { model.layouts.rename(l.id, $0) }
                    Spacer()
                    IconMenu("plus", "Add a box") { StageContentMenu(ws: ws, current: nil) { c in insert(c) } }
                    IconMenu("ellipsis", "More") { ItemMenu(list: model.layouts, item: l, duplicate: { model.layout = model.layouts.duplicate($0) }, delete: model.delete) }
                }
                BoxCanvas(size: l.size, items: l.boxes.filter { $0.content != .stageMessage }.map { b in .init(id: b.id, name: b.content.title(ws), frame: b.frame, note: isEmpty(values.value(b.content)) ? b.content.title(ws) : nil) }, selected: $box,
                          change: { id, f in if let i = layout.boxes.firstIndex(where: { $0.id == id }) { layout.boxes[i].frame = f } }, remove: remove) {
                    StageLayoutPreview(context: model.context, layout: l)
                }
                HStack(spacing: DS.Space.xs) {
                    if let i = l.boxes.firstIndex(where: { $0.id == box }) {
                        IconButton("square.3.layers.3d.top.filled", "Bring forward") { step { $0.boxes.swapAt(i, i + 1) } }.disabled(i == l.boxes.count - 1)
                        IconButton("square.3.layers.3d.bottom.filled", "Send back") { step { $0.boxes.swapAt(i, i - 1) } }.disabled(i == 0)
                        IconButton("plus.square.on.square", "Duplicate box") { var b = l.boxes[i]; b.id = UUID(); b.frame.x += 40; b.frame.y += 40; step { $0.boxes.append(b) }; box = b.id }
                        IconButton("trash", "Remove box") { remove(l.boxes[i].id) }
                    } else { Text(l.boxes.isEmpty ? "Add a box to start." : "Drag boxes to place them, or use the arrow keys.").font(DS.small).foregroundStyle(DS.ink3) }
                    Spacer()
                }.frame(height: DS.Height.control)
                Spacer(minLength: 0)
            }.padding(DS.Space.xl)
            Hairline(vertical: true)
            ScrollView { VStack(alignment: .leading, spacing: DS.Space.m) {
                if let i = l.boxes.firstIndex(where: { $0.id == box }) { BoxFields(ws: ws, box: Binding(get: { layout.boxes.first { $0.id == l.boxes[i].id } ?? l.boxes[i] }, set: { n in if let j = layout.boxes.firstIndex(where: { $0.id == n.id }) { layout.boxes[j] = n } })).id(l.boxes[i].id) }
                else { layoutFields(l) }
            }.padding(DS.Space.l) }.frame(width: 252)
        }
    }
    private func isEmpty(_ v: StageValues.Value) -> Bool { switch v { case .nothing: true; case .text(let s, _): s.isEmpty; default: false } }
    private func insert(_ c: StageLayoutSpec.Content) {
        let s = layout.size, picture = !c.showsWords
        var b = StageLayoutSpec.Box(c, frame: ProRect((s.width * 0.25).rounded(), (s.height * 0.35).rounded(), (s.width * 0.5).rounded(), (picture ? s.width * 0.5 * 9 / 16 : s.height * 0.2).rounded()))
        b.size = (s.height * 0.08).rounded(); step { $0.boxes.append(b) }; box = b.id
    }
    private func remove(_ id: UUID) {
        guard let b = layout.boxes.first(where: { $0.id == id }) else { return }
        step { $0.boxes.removeAll { $0.id == id } }; if box == id { box = nil }
        model.context.postUndoable("Removed “\(b.content.title(ws))”.", by: model.undo)
    }
    /// What is done with one click is a step of undo of its own.
    private func step(_ change: (inout StageLayoutSpec) -> Void) { model.undo.step { change(&layout) } }
    @ViewBuilder private func layoutFields(_ l: StageLayoutSpec) -> some View {
        SectionLabel("Shown on")
        let stage = screens.items.filter(\.isStage)
        if stage.isEmpty { Text("There is no stage screen yet.").font(DS.small).foregroundStyle(DS.ink3); Button("Set up screens") { model.section = .screens }.buttonStyle(.ds(.outline)) }
        ForEach(stage) { s in
            let on = StageCompositor.layout(for: s.id, in: ws).id == l.id
            Button { if !on { model.context.commands.run(.stageLayout(screen: s.id, layout: l.id)) } } label: { HStack { Text(s.name).lineLimit(1); Spacer(); Image(systemName: on ? "checkmark.circle.fill" : "circle").foregroundStyle(on ? DS.ink : DS.ink4) }.frame(minHeight: DS.Height.control).contentShape(.rect) }.buttonStyle(.plain).accessibilityAddTraits(on ? .isSelected : [])
        }
        SectionLabel("Layout").padding(.top, DS.Space.m)
        Field("Size") { HStack(spacing: DS.Space.xs) { NumberField("Width", $layout.size.width, in: 16...16384, width: 70); Times(); NumberField("Height", $layout.size.height, in: 16...16384, width: 70) } }
        Field("Background") { ColorDot("Background", $layout.background) }
    }
}

private struct BoxFields: View {
    let ws: Workspace
    @Binding var box: StageLayoutSpec.Box
    var body: some View {
        SectionLabel("Shows")
        Choice("Shows", current: box.content.title(ws)) { StageContentMenu(ws: ws, current: box.content) { box.content = $0 } }
        if case .text(let s) = box.content { TextField("Text", text: Binding(get: { s }, set: { box.content = .text($0) }), axis: .vertical).lineLimit(1...4).padding(.vertical, DS.Space.xs).dsField() }
        if box.content.showsWords {
            SectionLabel("Text").padding(.top, DS.Space.m)
            StageFont(font: $box.font)
            TextFitFields(TextFit(box)) { f in var n = TextFit(box); f(&n); n.put(in: &box) }
            Field("Colour") { ColorDot("Colour", $box.color) }
            Segments($box.alignment, [.init(ProElement.Alignment.left.rawValue, "Left", symbol: "text.alignleft"), .init(ProElement.Alignment.center.rawValue, "Centre", symbol: "text.aligncenter"), .init(ProElement.Alignment.right.rawValue, "Right", symbol: "text.alignright")], iconsOnly: true)
        }
        SectionLabel("Place").padding(.top, DS.Space.m)
        PlaceFields(frame: $box.frame)
    }
}
/// Family and style. Stage boxes store the exact font name.
private struct StageFont: View {
    @Binding var font: String
    var body: some View {
        let known = NSFont(name: font, size: 12), family = known?.familyName ?? font, faces = FontList.faces(family)
        FontPicker(family, isMissing: known == nil) { f in font = FontList.faces(f).first?.name ?? f }
        if faces.count > 1 { Choice("Style", known?.fontName, faces.map { ($0.name, $0.title) }) { font = $0 } }
    }
}
private struct StageLayoutPreview: NSViewRepresentable {
    let context: AppContext, layout: StageLayoutSpec
    final class Host: NSView {
        let picture: StageCompositor
        init(_ c: AppContext, _ l: StageLayoutSpec) { picture = StageCompositor(context: c, screenID: UUID()); picture.layout = l; super.init(frame: CGRect(x: 0, y: 0, width: 320, height: 180)); layer = picture.root; wantsLayer = true; resize(); picture.refresh(animated: false) }
        required init?(coder: NSCoder) { fatalError("not used") }
        private func resize() { picture.resize(to: bounds.size, scale: Double(window?.backingScaleFactor ?? 2)) }
        override func setFrameSize(_ s: NSSize) { super.setFrameSize(s); resize() }
        override func viewDidMoveToWindow() { super.viewDidMoveToWindow(); if window != nil { resize() } }
    }
    func makeNSView(context c: Context) -> Host { Host(context, layout) }
    func updateNSView(_ v: Host, context c: Context) { if v.picture.layout != layout { v.picture.layout = layout } }
}
