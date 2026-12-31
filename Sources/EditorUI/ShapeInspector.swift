import AppKit
import Core
import ProFormat
import Render
import SwiftUI

/// Place, outline and look of the selected objects.
struct ShapeInspector: View {
    @ObservedObject var editor: SlideEditor

    var body: some View {
        let list = editor.selected, one = list.count == 1 ? list.first : nil, locked = list.allSatisfy(\.isLocked), hidden = list.allSatisfy(\.isHidden)
        VStack(alignment: .leading, spacing: DS.Space.xl) {
            VStack(alignment: .leading, spacing: DS.Space.s) {
                HStack(spacing: DS.Space.s) {
                    if let one { TypedField("Object name", one.name) { v in editor.applySelected("Rename object", includingLocked: true) { $0.name = v } } }
                    else { Text("\(list.count) objects").foregroundStyle(DS.ink2).frame(maxWidth: .infinity, alignment: .leading) }
                    IconButton(locked ? "lock.fill" : "lock.open", locked ? "Unlock" : "Lock", active: locked) { editor.applySelected(locked ? "Unlock" : "Lock", includingLocked: true) { $0.isLocked = !locked } }
                    IconButton(hidden ? "eye.slash" : "eye", hidden ? "Show" : "Hide", active: hidden) { editor.applySelected(hidden ? "Show" : "Hide", includingLocked: true) { $0.isHidden = !hidden } }
                }
                if locked { Text(one == nil ? "Locked. Unlock them to make changes." : "Locked. Unlock it to make changes.").font(DS.small).foregroundStyle(DS.ink3) }
            }
            // A locked object takes no changes, so nothing here looks as if it did.
            VStack(alignment: .leading, spacing: DS.Space.xl) {
                place
                Hairline(); fill
                Hairline(); outline
                Hairline()
                VStack(alignment: .leading, spacing: DS.Space.s) {
                    MoreGroup("Shape", editor.common(\.shape).map(ShapeMenu.title) ?? "Several") { edges.padding(.bottom, DS.Space.l) }
                    MoreGroup("Soft edge", editor.selected.contains(where: \.feather.isEnabled) ? "On" : "Off") { softEdge.padding(.bottom, DS.Space.l) }
                    MoreGroup("Visibility", editor.selected.allSatisfy { $0.visibility == nil } ? "Always" : "With conditions") { VisibilityControls(editor: editor).padding(.bottom, DS.Space.l) }
                }
            }.disabled(locked).opacity(locked ? 0.45 : 1)
        }
    }

    // MARK: Place
    private func frame(_ k: WritableKeyPath<ProRect, Double>) -> Double? { editor.common { $0.frame[keyPath: k] } }
    private func setFrame(_ name: String, _ f: @escaping (inout ProRect, ProElement) -> Void) { editor.applySelected(name) { e in var r = e.frame; f(&r, e); e.setFrame(r); SlideEditor.settle(&e) } }
    @ViewBuilder private var place: some View {
        let many = editor.selection.count > 1
        PropertyGroup("Position and size") {
            Grid(horizontalSpacing: DS.Space.s, verticalSpacing: DS.Space.s) {
                GridRow { NumberField("X", frame(\.x), caption: "X", digits: 1) { v in setFrame("Move") { r, _ in r.x = v } }; NumberField("Y", frame(\.y), caption: "Y", digits: 1) { v in setFrame("Move") { r, _ in r.y = v } } }
                GridRow {
                    NumberField("Width", frame(\.width), caption: "W", in: 1...100_000, digits: 1) { v in setFrame("Resize") { r, e in if e.isAspectLocked, r.width > 0 { r.height *= v / r.width }; r.width = v } }
                    NumberField("Height", frame(\.height), caption: "H", in: 1...100_000, digits: 1) { v in setFrame("Resize") { r, e in if e.isAspectLocked, r.height > 0 { r.width *= v / r.height }; r.height = v } }
                }
            }
            HStack(spacing: 2) {
                NumberField("Angle", editor.common(\.rotation), caption: "Angle", in: -360...360, digits: 1, unit: "°") { v in editor.applySelected("Rotate") { $0.rotation = (v.truncatingRemainder(dividingBy: 360) + 360).truncatingRemainder(dividingBy: 360) } }.padding(.trailing, DS.Space.xs)
                IconButton("arrow.left.and.right.righttriangle.left.righttriangle.right", "Mirror left to right", active: editor.common(\.flippedHorizontally) == true) { editor.applySelected("Mirror") { $0.flippedHorizontally.toggle() } }
                IconButton("arrow.up.and.down.righttriangle.up.righttriangle.down", "Mirror top to bottom", active: editor.common(\.flippedVertically) == true) { editor.applySelected("Mirror") { $0.flippedVertically.toggle() } }
                IconButton("aspectratio", "Keep proportions", active: editor.common(\.isAspectLocked) == true) { let on = editor.common(\.isAspectLocked) != true; editor.applySelected("Keep proportions") { $0.isAspectLocked = on } }
                IconButton("arrow.up.left.and.arrow.down.right", "Fill slide") { editor.fillSlide() }
            }
            Field("Opacity") {
                SlimSlider("Opacity", value: Binding(get: { editor.common(\.opacity) ?? 1 }, set: { v in editor.applySelected("Opacity") { $0.opacity = (v * 100).rounded() / 100 } })).frame(width: 96)
                NumberField("Opacity", editor.common { $0.opacity * 100 }, in: 0...100, unit: "%", width: 66) { v in editor.applySelected("Opacity") { $0.opacity = v / 100 } }
            }
        }
        PropertyGroup(many ? "Align to each other" : "Align to the slide") {
            HStack(spacing: 0) {
                tool("align.horizontal.left", "Align left") { editor.align(.left) }; tool("align.horizontal.center", "Align centre") { editor.align(.centerX) }; tool("align.horizontal.right", "Align right") { editor.align(.right) }
                tool("align.vertical.top", "Align top") { editor.align(.top) }; tool("align.vertical.center", "Align middle") { editor.align(.centerY) }; tool("align.vertical.bottom", "Align bottom") { editor.align(.bottom) }
                if editor.selection.count > 2 { tool("distribute.horizontal.center", "Distribute horizontally") { editor.distribute(horizontally: true) }; tool("distribute.vertical.center", "Distribute vertically") { editor.distribute(horizontally: false) } }
            }
            HStack(spacing: 0) {
                tool("square.3.layers.3d.top.filled", "Bring to front") { editor.arrange(.front) }; tool("square.2.layers.3d.top.filled", "Bring forward") { editor.arrange(.forward) }
                tool("square.2.layers.3d.bottom.filled", "Send backward") { editor.arrange(.backward) }; tool("square.3.layers.3d.bottom.filled", "Send to back") { editor.arrange(.back) }
            }
        }
    }
    private func tool(_ s: String, _ t: String, _ f: @escaping () -> Void) -> some View { IconButton(s, t, action: f) }

    // MARK: Fill
    enum FillKind: Hashable { case color, gradient, media, other
        init(_ e: ProElement) { self = e.fillMedia != nil ? .media : e.fillGradient != nil ? .gradient : e.fillColor != nil || e.raw.at(1, 9)?.has(5) != true ? .color : .other }
    }
    @ViewBuilder private var fill: some View {
        SwitchGroup("Fill", editor.common(\.fillEnabled) ?? true) { on in editor.applySelected("Fill") { $0.fillEnabled = on; if on, FillKind($0) == .color, $0.fillColor == nil { $0.fill(with: ProColor(0.18, 0.44, 0.60)) } } } content: {
            let kind = editor.common(FillKind.init), first = editor.selected.first
            Segments(Binding(get: { kind }, set: { k in if let k { setFill(k) } }), [.init(FillKind.color, "Colour"), .init(.gradient, "Gradient"), .init(.media, "Media")])
            switch kind {
            case .color:
                let c = editor.common(\.fillColor) ?? nil
                HStack(spacing: DS.Space.s) { ColorDot("Fill colour", c) { v in editor.applySelected("Fill colour") { $0.fill(with: v) } }; Text(c.map { "#\($0.hex)" } ?? "Several colours").font(DS.small).foregroundStyle(DS.ink3) }
            case .gradient: if let g = first?.fillGradient { GradientEditor(gradient: g) { n in editor.applySelected("Fill gradient") { $0.fillGradient = n } } }
            case .media: if let m = first?.fillMedia { MediaControls(editor: editor, media: m) }
            case .other: Text("Filled with something this app does not show, such as a web page. It is kept as it is.").font(DS.small).foregroundStyle(DS.ink3)
            case nil: Text("The selected objects are filled in different ways.").font(DS.small).foregroundStyle(DS.ink3)
            }
        }
    }
    private func setFill(_ k: FillKind) {
        switch k {
        case .color: editor.applySelected("Fill colour") { $0.fill(with: $0.fillGradient?.stops.first?.color ?? ProColor(0.18, 0.44, 0.60)) }
        case .gradient: editor.applySelected("Fill gradient") { e in let c = e.fillColor ?? ProColor(0.16, 0.45, 0.62); e.fillGradient = ProGradient(stops: [.init(c, 0), .init(ProColor(c.r * 0.35, c.g * 0.35, c.b * 0.45, c.a), 1)]) }
        case .media: MediaControls.choose(editor)
        case .other: break
        }
    }

    // MARK: Outline, shadow, soft edge, shape
    @ViewBuilder private var outline: some View {
        SwitchGroup("Outline", editor.common(\.strokeEnabled) ?? true) { on in editor.applySelected("Outline") { $0.strokeEnabled = on; if on, $0.strokeWidth == 0 { $0.strokeWidth = 3 } } } content: {
            HStack(spacing: DS.Space.s) {
                ColorDot("Outline colour", editor.common(\.strokeColor)) { c in editor.applySelected("Outline colour") { $0.strokeColor = c } }
                NumberField("Width", editor.common(\.strokeWidth), caption: "Width", in: 0...500, digits: 1) { v in editor.applySelected("Outline width") { $0.strokeWidth = v } }
            }
            Choice("Outline style", editor.common(\.strokeStyle), [(0, "Solid"), (1, "Dots"), (2, "Short dashes"), (3, "Long dashes")]) { v in editor.applySelected("Outline style") { $0.strokeStyle = v } }
        }
        SwitchGroup("Shadow", editor.common(\.shadowEnabled) ?? true) { on in editor.applySelected("Shadow") { if on, $0.shadow.opacity == 0 { $0.shadow = ProShadow() }; $0.shadowEnabled = on } } content: {
            ShadowEditor(shadow: editor.selected.first?.shadow ?? ProShadow()) { s in editor.applySelected("Shadow") { $0.shadow = s } }
        }
    }
    @ViewBuilder private var edges: some View {
        let shape = editor.common(\.shape)
        VStack(alignment: .leading, spacing: DS.Space.m) {
            Choice("Shape", current: shape.map(ShapeMenu.title) ?? "Several shapes") { ShapeMenu { s, _ in editor.applySelected("Shape") { $0.setShape(s) } } }
            switch shape {
            case .rounded(let r): Field("Corners") { SlimSlider("Corner radius", value: Binding(get: { r * 2 }, set: { v in editor.applySelected("Corner radius") { $0.setShape(.rounded((v * 50).rounded() / 100)) } })).frame(width: 150) }
            case .polygon(let n): NumberField("Sides", Double(n), caption: "Sides", in: 3...24) { v in editor.applySelected("Sides") { $0.setShape(.polygon(sides: Int(v))) } }
            case .star(let n, let r): HStack(spacing: DS.Space.s) { NumberField("Points", Double(n), caption: "Points", in: 3...40) { v in editor.applySelected("Star") { $0.setShape(.star(points: Int(v), inner: r)) } }; NumberField("Depth", (1 - r) * 100, caption: "Depth", in: 0...98, unit: "%") { v in editor.applySelected("Star") { $0.setShape(.star(points: n, inner: 1 - v / 100)) } } }
            case .arrow(let x, let y): arrow(x, y) { ProShape.arrow(x: $0, y: $1) }
            case .doubleArrow(let x, let y): arrow(x, y) { ProShape.doubleArrow(x: $0, y: $1) }
            default: EmptyView()
            }
            if let e = editor.selected.first, editor.selected.count == 1 {
                let on = editor.tool == .points(e.id)
                HStack(spacing: DS.Space.s) {
                    Button(on ? "Finish points" : "Edit points") { editor.tool = on ? .select : .points(e.id) }.buttonStyle(.ds(.outline))
                    if e.shape == .custom { Toggle("Closed", isOn: Binding(get: { e.isPathClosed }, set: { v in editor.applySelected("Close path") { $0.setPath($0.path, closed: v) } })).toggleStyle(.ds) }
                }
                if on { Text("Double-click the outline to add a point, a point to bend it.").font(DS.caption).foregroundStyle(DS.ink3) }
            }
        }
    }
    private var softEdge: some View {
        SwitchGroup("Blur the edge", editor.common(\.feather.isEnabled) ?? true) { on in editor.applySelected("Soft edge") { $0.feather.isEnabled = on; if on, $0.feather.radius <= 0.05 { $0.feather.radius = 0.2 } } } content: {
            Choice("Where", editor.common(\.feather.style), [(.inside, "Inside the edge"), (.center, "Across the edge"), (.outside, "Outside the edge")]) { v in editor.applySelected("Soft edge") { $0.feather.style = v } }
            Field("Strength") { SlimSlider("Strength", value: Binding(get: { editor.selected.first?.feather.radius ?? 0 }, set: { v in editor.applySelected("Soft edge") { $0.feather.radius = (v * 100).rounded() / 100 } })).frame(width: 150) }
        }
    }
    private func arrow(_ x: Double, _ y: Double, _ make: @escaping (Double, Double) -> ProShape) -> some View {
        HStack(spacing: DS.Space.s) {
            NumberField("Head", (1 - x) * 100, caption: "Head", in: 2...98, unit: "%") { v in editor.applySelected("Arrow") { $0.setShape(make(1 - v / 100, y)) } }
            NumberField("Shaft", (1 - 2 * y) * 100, caption: "Shaft", in: 2...100, unit: "%") { v in editor.applySelected("Arrow") { $0.setShape(make(x, (1 - v / 100) / 2)) } }
        }
    }
}

/// Every ready-made shape, for adding one and for changing one.
struct ShapeMenu: View {
    static let all: [(ProShape, String, String)] = [(.rectangle, "Rectangle", "rectangle"), (.rounded(0.2), "Rounded rectangle", "rectangle.roundedtop"), (.ellipse, "Ellipse", "circle"), (.triangle, "Triangle", "triangle"), (.rightTriangle, "Right triangle", "righttriangle"), (.rhombus, "Rhombus", "diamond"),
        (.polygon(sides: 6), "Polygon", "hexagon"), (.star(points: 5, inner: 0.4), "Star", "star"), (.arrow(x: 0.6, y: 0.25), "Arrow", "arrowshape.right"), (.doubleArrow(x: 0.75, y: 0.25), "Double arrow", "arrowshape.left.arrowshape.right")]
    static func title(_ s: ProShape) -> String { all.first { $0.0.code == s.code }?.1 ?? "Own path" }
    let pick: (ProShape, String) -> Void
    var body: some View { ForEach(Self.all, id: \.1) { s in Button { pick(s.0, s.1) } label: { Label(s.1, systemImage: s.2) } } }
}

struct MediaControls: View {
    @ObservedObject var editor: SlideEditor
    let media: ProMedia
    static func choose(_ editor: SlideEditor) { MediaPicker.pick(many: false) { if let u = $0.first { put(u, editor) }; editor.commit() } }
    static func put(_ url: URL, _ editor: SlideEditor) {
        guard let new = SlideEditor.object(for: url, in: editor.context, slide: editor.slide, name: "", at: nil)?.fillMedia else { return }
        editor.applySelected("Media") { e in var m = new; if let old = e.fillMedia { m.scaling = old.scaling; m.alignment = old.alignment; m.blursEdges = old.blursEdges } else { m.scaling = .fill }; e.fillEnabled = true; e.fill(with: m) }
    }
    private func change(_ name: String, _ f: @escaping (inout ProMedia) -> Void) { editor.applySelected(name) { e in if var m = e.fillMedia { f(&m); e.fill(with: m) } } }
    var body: some View {
        let file = editor.context.resolve(media.url), name = media.url?.lastPathComponent ?? "No file", bin = editor.context.workspace.media.items.flatMap(\.items).filter { $0.kind == .image || $0.kind == .video }
        HStack(spacing: DS.Space.m) {
            Group { if let img = ImageCache.shared.image(file) { Image(decorative: img, scale: 1).resizable().scaledToFill() } else { Image(systemName: "questionmark.folder").foregroundStyle(DS.warn) } }.frame(width: 64, height: 40).clipShape(.rect(cornerRadius: DS.Radius.s, style: .continuous))
            Text(file == nil ? "\(name) was not found" : name).font(DS.small).foregroundStyle(file == nil ? DS.warn : DS.ink2).lineLimit(2).truncationMode(.middle)
        }
        Choice("Change media", current: "Change…") {
            Button("Choose a file…") { Self.choose(editor) }
            if !bin.isEmpty { Menu("From the media bin") { ForEach(bin) { i in Button(i.name) { Self.put(URL(fileURLWithPath: i.path), editor); editor.commit() } } } }
        }
        if media.content == .video { Text("Shown as a still picture in the editor.").font(DS.caption).foregroundStyle(DS.ink3) }
        Choice("How it fills", media.scaling, [(.fit, "Fit inside"), (.fill, "Fill and crop"), (.stretch, "Stretch")]) { v in change("Media scaling") { $0.scaling = v } }
        if media.scaling == .fit || media.scaling == .fill {
            Choice("Keep in view", media.alignment, [(0, "Middle"), (1, "Top left"), (2, "Top"), (3, "Top right"), (4, "Right"), (5, "Bottom right"), (6, "Bottom"), (7, "Bottom left"), (8, "Left")]) { v in change("Media alignment") { $0.alignment = v } }
        }
        if media.scaling == .fit { Toggle("Blurred edges", isOn: Binding(get: { media.blursEdges }, set: { v in change("Blurred edges") { $0.blursEdges = v } })).toggleStyle(.ds) }
        HStack(spacing: 2) {
            IconButton("arrow.left.and.right.righttriangle.left.righttriangle.right", "Mirror picture left to right", active: media.flippedHorizontally) { change("Mirror picture") { $0.flippedHorizontally.toggle() } }
            IconButton("arrow.up.and.down.righttriangle.up.righttriangle.down", "Mirror picture top to bottom", active: media.flippedVertically) { change("Mirror picture") { $0.flippedVertically.toggle() } }
            Spacer()
            Toggle("Crop", isOn: Binding(get: { media.crop != nil }, set: { on in change("Crop") { $0.crop = on ? ProInsets() : nil } })).toggleStyle(.ds).fixedSize()
        }
        if let c = media.crop {
            Grid(horizontalSpacing: DS.Space.s, verticalSpacing: DS.Space.s) {
                GridRow { crop("Left", c, \.left, \.right); crop("Right", c, \.right, \.left) }
                GridRow { crop("Top", c, \.top, \.bottom); crop("Bottom", c, \.bottom, \.top) }
            }
        }
    }
    private func crop(_ t: String, _ c: ProInsets, _ k: WritableKeyPath<ProInsets, Double>, _ opposite: KeyPath<ProInsets, Double>) -> some View {
        NumberField("Cut off: \(t.lowercased())", c[keyPath: k] * 100, caption: t, in: 0...max(0, 95 - c[keyPath: opposite] * 100), unit: "%") { v in change("Crop") { var i = $0.crop ?? ProInsets(); i[keyPath: k] = v / 100; $0.crop = i } }
    }
}

/// When the object is seen on air.
struct VisibilityControls: View {
    @ObservedObject var editor: SlideEditor
    private typealias Playing = ProVisibility.Playing
    private func change(_ f: @escaping (inout ProVisibility) -> Void) { editor.applySelected("Visibility") { e in var v = e.visibility ?? ProVisibility(); f(&v); e.visibility = v.conditions.isEmpty ? nil : v } }
    var body: some View {
        let v = editor.selected.first?.visibility
        PropertyGroup("Show only when") {
            if let v {
                if v.conditions.count > 1 { Choice("How conditions combine", v.mode, [(.all, "All of these are true"), (.any, "Any of these is true"), (.none, "None of these is true")]) { m in change { $0.mode = m } } }
                ForEach(Array(v.conditions.enumerated()), id: \.offset) { i, c in row(i, c) }
            }
        } extra: {
            Menu {
                Button("Object has text") { if let o = objects.first { add(.element(id: o.id, name: o.name, hasText: true)) } }.disabled(objects.isEmpty)
                Button("Timer") { if let t = timers.first { add(.timer(id: t.id, name: t.name, .hasTimeLeft)) } }.disabled(timers.isEmpty)
                Button("Video") { add(.video(.isRunning)) }; Button("Audio") { add(.audio(.isRunning)) }; Button("Recording") { add(.recording(true)) }; Button("Video input") { add(.videoInput(index: 0, true)) }
            } label: { Image(systemName: "plus").font(DS.small).foregroundStyle(DS.ink2).frame(width: 28, height: 28).contentShape(.rect) }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).help("Add a condition").accessibilityLabel("Add a condition")
        }
    }
    private func add(_ c: ProVisibility.Condition) { change { $0.conditions.append(c) } }
    private var objects: [ProReference] { editor.elements.filter { !editor.selection.contains($0.id) && $0.isTextBox }.map { ProReference(id: $0.id, name: $0.title) } }
    private var timers: [ProReference] { editor.context.workspace.timers.items.map { ProReference(id: $0.id.uuidString, name: $0.name) } }
    private static let playing: [(Playing, String)] = [(.isRunning, "is running"), (.isStopped, "is stopped"), (.hasTimeLeft, "has time left"), (.hasEnded, "has ended")]
    private static let looping: [(Playing, String)] = [(.isLooping, "repeats"), (.isNotLooping, "does not repeat")]
    private func put(_ i: Int, _ c: ProVisibility.Condition) { change { if $0.conditions.indices.contains(i) { $0.conditions[i] = c } } }
    @ViewBuilder private func row(_ i: Int, _ c: ProVisibility.Condition) -> some View {
        HStack(spacing: DS.Space.xs) {
            switch c {
            case .element(let id, let name, let has):
                pick("Object", ProReference(id: id, name: name), objects) { put(i, .element(id: $0.id, name: $0.name, hasText: has)) }
                Choice("State", has, [(true, "has text"), (false, "is empty")]) { put(i, .element(id: id, name: name, hasText: $0)) }
            case .timer(let id, let name, let p):
                pick("Timer", ProReference(id: id, name: name), timers) { put(i, .timer(id: $0.id, name: $0.name, p)) }
                Choice("State", p, Self.playing) { put(i, .timer(id: id, name: name, $0)) }
            case .video(let p): FieldLabel("Video"); Choice("State", p, Self.playing + Self.looping) { put(i, .video($0)) }
            case .audio(let p): FieldLabel("Audio"); Choice("State", p, Self.playing + Self.looping) { put(i, .audio($0)) }
            case .recording(let on): FieldLabel("Recording"); Choice("State", on, [(true, "is on"), (false, "is off")]) { put(i, .recording($0)) }
            case .videoInput(let n, let on):
                let inputs = editor.context.workspace.media.items.flatMap(\.items).filter { $0.kind == .input }
                Choice("Video input", n, (0..<max(n + 1, inputs.count, 1)).map { ($0, inputs.indices.contains($0) ? inputs[$0].name : "Input \($0 + 1)") }) { put(i, .videoInput(index: $0, on)) }
                Choice("State", on, [(true, "is on air"), (false, "is not on air")]) { put(i, .videoInput(index: n, $0)) }
            case .other: FieldLabel("Condition from another program")
            }
            IconButton("minus", "Remove this condition", size: 28) { change { if $0.conditions.indices.contains(i) { $0.conditions.remove(at: i) } } }
        }
    }
    private func FieldLabel(_ s: String) -> some View { Text(s).font(DS.body).foregroundStyle(DS.ink2).lineLimit(1).frame(maxWidth: .infinity, alignment: .leading) }
    private func pick(_ label: String, _ now: ProReference, _ list: [ProReference], _ set: @escaping (ProReference) -> Void) -> some View {
        let found = now.find(in: list, id: \.id, name: \.name)
        return Choice(label, current: found?.name ?? "\(now.name) (not found)") { ForEach(list, id: \.id) { r in Button(r.name) { set(r) } } }
    }
}
