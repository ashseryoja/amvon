import AppKit
import SwiftUI
import Core
import ProFormat
import Render

extension StageLayoutSpec.Content {
    @MainActor func title(_ ws: Workspace) -> String {
        switch self {
        case .text(let s): s.isEmpty ? "Text" : "Text: \(s)"; case .currentSlideText: "Words now"; case .nextSlideText: "Words next"; case .currentSlideImage: "Slide now"; case .nextSlideImage: "Slide next"
        case .currentNotes: "Notes now"; case .nextNotes: "Notes next"; case .clock: "Clock"; case .timer(let id): "Timer: \(ws.timers.items.first { $0.id == id }?.name ?? "missing")"
        case .videoCountdown: "Video time left"; case .audioCountdown: "Audio time left"; case .stageMessage: "Stage message"; case .screenPreview(let id): "Screen: \(ws.screens.items.first { $0.id == id }?.name ?? "missing")"
        case .groupName: "Group name"; case .slideCount: "Slide number"; case .presentationName: "Presentation name"; case .chordChart: "Chord chart"; case .timecode: "Timecode"; case .captureStatus: "Recording status"
        }
    }
    var showsWords: Bool { switch self { case .currentSlideImage, .nextSlideImage, .screenPreview, .chordChart: false; default: true } }
    static let groups: [(String, [Self])] = [("Slides", [.currentSlideText, .nextSlideText, .currentSlideImage, .nextSlideImage, .currentNotes, .nextNotes]), ("About the song", [.groupName, .slideCount, .presentationName, .chordChart]),
                                             ("Time", [.clock, .videoCountdown, .audioCountdown, .timecode]), ("Other", [.stageMessage, .captureStatus])]
}
/// Everything a box can show, as menu items.
struct StageContentMenu: View {
    let ws: Workspace, current: StageLayoutSpec.Content?, pick: (StageLayoutSpec.Content) -> Void
    var body: some View {
        ForEach(StageLayoutSpec.Content.groups, id: \.0) { g in
            Section(g.0) {
                ForEach(g.1, id: \.self) { c in item(c) }
                if g.0 == "Time" { ForEach(ws.timers.items) { t in item(.timer(t.id)) } }
                if g.0 == "Other" { ForEach(ws.screens.items.filter { !$0.isStage }) { s in item(.screenPreview(s.id)) }; if case .text = current { item(current!) } else { Button("Typed text") { pick(.text("Text")) } } }
            }
        }
    }
    @ViewBuilder private func item(_ c: StageLayoutSpec.Content) -> some View { if current == nil { Button(c.title(ws)) { pick(c) } } else { Tick(c.title(ws), c == current) { pick(c) } } }
}

struct StageLayoutsView: View {
    @ObservedObject var model: ScreensModel
    @ObservedObject private var store: Store<StageLayoutSpec>
    @ObservedObject private var screens: Store<ScreenSpec>
    @ObservedObject private var live: LiveState
    @State private var box: UUID?
    @State private var deleting: StageLayoutSpec?
    init(model m: ScreensModel) { model = m; store = m.context.workspace.stageLayouts; screens = m.context.workspace.screens; live = m.context.live }
    private var ws: Workspace { model.context.workspace }
    private var selected: StageLayoutSpec? { store[id: model.layout ?? UUID()] ?? store.items.first }

    var body: some View {
        HStack(spacing: 0) {
            SideList("Layouts") {
                IconMenu("plus", "Add a layout") {
                    Button("Empty") { add(StageLayoutSpec(name: "Layout")) }; Divider()
                    Section("Start from") { ForEach(StageLayoutSpec.startingLayouts) { l in Button(l.name) { add(l) } } }
                }
            } rows: {
                ForEach(store.items) { l in
                    let users = screens.items.filter { $0.isStage && StageCompositor.layout(for: $0.id, in: ws).id == l.id }
                    SideRow(l.name, selected: l.id == selected?.id) { model.layout = l.id; box = nil } trailing: { if !users.isEmpty { Image(systemName: "display").font(DS.caption).foregroundStyle(DS.ink3).help("Shown on \(users.map(\.name).formatted())") } }
                        .contextMenu { Button("Duplicate") { duplicate(l) }; Button("Move up") { store.move(l.id, by: -1) }.disabled(l.id == store.items.first?.id); Button("Move down") { store.move(l.id, by: 1) }.disabled(l.id == store.items.last?.id); Divider(); Button("Delete…") { deleting = l } }
                }
            }
            Hairline(vertical: true)
            if let l = selected { editor(l, store.binding(l)) }
            else { EmptyState("music.mic", "No layouts yet", hint: "A layout says what the people on stage see: words, notes, timers and the clock.") { Button("Add three to start with") { store.items = StageLayoutSpec.startingLayouts }.buttonStyle(.ds(.primary)) } }
        }
        .alert("Delete “\(deleting?.name ?? "")”?", isPresented: Binding(get: { deleting != nil }, set: { if !$0 { deleting = nil } })) {
            Button("Cancel", role: .cancel) {}; Button("Delete", role: .destructive) { if let d = deleting { store.items.removeAll { $0.id == d.id }; box = nil } }
        } message: { Text("Stage screens that use it show the first layout instead. This cannot be undone.") }
    }
    private func add(_ l: StageLayoutSpec) {
        var l = l; l.id = UUID(); l.name = model.free(l.name, store.items.map(\.name)); for i in l.boxes.indices { l.boxes[i].id = UUID() }
        if let s = screens.items.first(where: \.isStage), l.boxes.isEmpty { l.size = s.size }
        store.items.append(l); model.layout = l.id; box = nil
    }
    private func duplicate(_ l: StageLayoutSpec) { var c = l; c.name += " copy"; add(c) }

    private func editor(_ l: StageLayoutSpec, _ layout: Binding<StageLayoutSpec>) -> some View {
        let values = StageValues(model.context)
        return HStack(spacing: 0) {
            VStack(spacing: DS.Space.m) {
                HStack(spacing: DS.Space.s) {
                    NameField("Name", l.name) { layout.wrappedValue.name = $0 }.frame(width: 200).id(l.id)
                    Spacer()
                    IconMenu("plus", "Add a box") { StageContentMenu(ws: ws, current: nil) { c in insert(c, layout) } }
                    IconMenu("ellipsis", "More") { Button("Duplicate layout") { duplicate(l) }; Divider(); Button("Delete layout…") { deleting = l } }
                }
                BoxCanvas(size: l.size, items: l.boxes.map { b in .init(id: b.id, name: b.content.title(ws), frame: b.frame, note: isEmpty(values.value(b.content)) ? b.content.title(ws) : nil) }, selected: $box,
                          change: { id, f in if let i = layout.wrappedValue.boxes.firstIndex(where: { $0.id == id }) { layout.wrappedValue.boxes[i].frame = f } }, remove: { id in layout.wrappedValue.boxes.removeAll { $0.id == id } }) {
                    StageLayoutPreview(context: model.context, layout: l)
                }
                HStack(spacing: DS.Space.xs) {
                    if let i = l.boxes.firstIndex(where: { $0.id == box }) {
                        IconButton("square.3.layers.3d.top.filled", "Bring forward") { layout.wrappedValue.boxes.swapAt(i, i + 1) }.disabled(i == l.boxes.count - 1)
                        IconButton("square.3.layers.3d.bottom.filled", "Send back") { layout.wrappedValue.boxes.swapAt(i, i - 1) }.disabled(i == 0)
                        IconButton("plus.square.on.square", "Duplicate box") { var b = l.boxes[i]; b.id = UUID(); b.frame.x += 40; b.frame.y += 40; layout.wrappedValue.boxes.append(b); box = b.id }
                        IconButton("trash", "Remove box") { layout.wrappedValue.boxes.remove(at: i); box = nil }
                    } else { Text(l.boxes.isEmpty ? "Add a box to start." : "Drag boxes to place them, or use the arrow keys.").font(DS.small).foregroundStyle(DS.ink3) }
                    Spacer()
                }.frame(height: DS.Height.control)
                Spacer(minLength: 0)
            }.padding(DS.Space.xl)
            Hairline(vertical: true)
            ScrollView { VStack(alignment: .leading, spacing: DS.Space.m) {
                if let i = l.boxes.firstIndex(where: { $0.id == box }) { BoxFields(ws: ws, box: Binding(get: { layout.wrappedValue.boxes.first { $0.id == l.boxes[i].id } ?? l.boxes[i] }, set: { n in if let j = layout.wrappedValue.boxes.firstIndex(where: { $0.id == n.id }) { layout.wrappedValue.boxes[j] = n } })).id(l.boxes[i].id) }
                else { layoutFields(l, layout) }
            }.padding(DS.Space.l) }.frame(width: 252)
        }
    }
    private func isEmpty(_ v: StageValues.Value) -> Bool { switch v { case .nothing: true; case .text(let s, _): s.isEmpty; default: false } }
    private func insert(_ c: StageLayoutSpec.Content, _ l: Binding<StageLayoutSpec>) {
        let s = l.wrappedValue.size, picture = !c.showsWords
        var b = StageLayoutSpec.Box(c, frame: ProRect((s.width * 0.25).rounded(), (s.height * 0.35).rounded(), (s.width * 0.5).rounded(), (picture ? s.width * 0.5 * 9 / 16 : s.height * 0.2).rounded()))
        b.size = (s.height * 0.08).rounded(); l.wrappedValue.boxes.append(b); box = b.id
    }
    @ViewBuilder private func layoutFields(_ l: StageLayoutSpec, _ layout: Binding<StageLayoutSpec>) -> some View {
        SectionLabel("Shown on")
        let stage = screens.items.filter(\.isStage)
        if stage.isEmpty { Text("There is no stage screen yet.").font(DS.small).foregroundStyle(DS.ink3); Button("Set up screens") { model.section = .screens }.buttonStyle(.ds(.outline)) }
        ForEach(stage) { s in
            let on = StageCompositor.layout(for: s.id, in: ws).id == l.id
            Button { if !on { model.context.commands.run(.stageLayout(screen: s.id, layout: l.id)) } } label: { HStack { Text(s.name).lineLimit(1); Spacer(); Image(systemName: on ? "checkmark.circle.fill" : "circle").foregroundStyle(on ? DS.ink : DS.ink4) }.frame(minHeight: DS.Height.control).contentShape(.rect) }.buttonStyle(.plain).accessibilityAddTraits(on ? .isSelected : [])
        }
        SectionLabel("Layout").padding(.top, DS.Space.m)
        Field("Size") { HStack(spacing: DS.Space.xs) { NumberField("Width", layout.size.width, in: 16...16384, width: 58); Times(); NumberField("Height", layout.size.height, in: 16...16384, width: 58) } }
        Field("Background") { ColorDot("Background", layout.background) }
        if !l.boxes.contains(where: { $0.content == .stageMessage }) { Text("Without a box for the stage message, it appears across the bottom.").font(DS.caption).foregroundStyle(DS.ink3).fixedSize(horizontal: false, vertical: true) }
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
            FontPicker(font: $box.font)
            Field("Size") { NumberField("Size", $box.size, in: 4...2000, width: 62) }
            Field("Colour") { ColorDot("Colour", $box.color) }
            Segments($box.alignment, [.init(ProElement.Alignment.left.rawValue, "Left", symbol: "text.alignleft"), .init(ProElement.Alignment.center.rawValue, "Centre", symbol: "text.aligncenter"), .init(ProElement.Alignment.right.rawValue, "Right", symbol: "text.alignright")], iconsOnly: true)
            Toggle("Shrink to fit", isOn: $box.fitsText).toggleStyle(.ds)
        }
        SectionLabel("Place").padding(.top, DS.Space.m)
        PlaceFields(frame: $box.frame)
    }
}
/// Family and style. Stage boxes store the exact font name.
struct FontPicker: View {
    @Binding var font: String
    private var family: String { NSFont(name: font, size: 12)?.familyName ?? font }
    private var members: [(name: String, title: String)] { (NSFontManager.shared.availableMembers(ofFontFamily: family) ?? []).compactMap { m in (m[0] as? String).flatMap { n in (m[1] as? String).map { (n, $0) } } } }
    var body: some View {
        let ps = NSFont(name: font, size: 12)?.fontName
        Choice("Font", current: family) { ForEach(NSFontManager.shared.availableFontFamilies, id: \.self) { f in Tick(f, f == family) { font = (NSFontManager.shared.availableMembers(ofFontFamily: f)?.first?[0] as? String) ?? f } } }
        if members.count > 1 { Choice("Style", current: members.first { $0.name == ps }?.title ?? "Regular") { ForEach(members, id: \.name) { m in Tick(m.title, m.name == ps) { font = m.name } } } }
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
