import AppKit
import Combine
import Core
import ProFormat
import Render
import SwiftUI

/// Words of the selected objects. Letters selected while typing change alone, otherwise whole boxes do.
struct TextInspector: View {
    @ObservedObject var editor: SlideEditor
    typealias Attributes = TextStyle.Attributes

    private func shared<T: Equatable>(_ runs: [Attributes], _ get: (Attributes) -> T) -> T? { let v = runs.map(get); return v.dropFirst().allSatisfy { $0 == v[0] } ? v.first : nil }

    var body: some View {
        let runs = editor.textAttributes
        VStack(alignment: .leading, spacing: DS.Space.xl) {
            letters(runs)
            Hairline(); alignment(runs)
            Hairline(); decoration(runs)
            Hairline()
            VStack(alignment: .leading, spacing: DS.Space.s) {
                MoreGroup("Spacing and margins", spacingSummary(runs)) { VStack(alignment: .leading, spacing: DS.Space.xl) { spacing(runs); margins }.padding(.bottom, DS.Space.l) }
                MoreGroup("Lines", lineSummary(runs)) { VStack(alignment: .leading, spacing: DS.Space.l) { lines; bar; ListControls(editor: editor, runs: runs) }.padding(.bottom, DS.Space.l) }
                MoreGroup("Scrolling", editor.selected.contains(where: \.scroller.isEnabled) ? "On" : "Off") { scrolling.padding(.bottom, DS.Space.l) }
                MoreGroup("Live text", LinkControls.summary(editor)) { LinkControls(editor: editor).padding(.bottom, DS.Space.l) }
            }
        }
    }

    // MARK: Letters
    @ViewBuilder private func letters(_ runs: [Attributes]) -> some View {
        let family = shared(runs, TextStyle.family), missing = runs.contains { $0[.proMissingFont] != nil }
        PropertyGroup("Font") {
            FontPicker(family, isMissing: missing) { f in editor.style("Font") { TextStyle.setFamily(f, &$0) } }
            if missing { Text("Not installed here. The name stays in the file.").font(DS.caption).foregroundStyle(DS.warn) }
            let faces = family.map(FontList.faces) ?? [], face = shared(runs) { TextStyle.font($0).fontName }
            Choice("Style", missing ? nil : face, faces.map { ($0.name, $0.title) }) { n in editor.style("Font style") { TextStyle.setFace(n, &$0) } }.disabled(faces.isEmpty || missing)
            HStack(spacing: 2) {
                let on = { (t: NSFontTraitMask) in !runs.isEmpty && runs.allSatisfy { TextStyle.has(t, $0) } }, line = { (k: NSAttributedString.Key) in !runs.isEmpty && runs.allSatisfy { ($0[k] as? Int ?? 0) != 0 } }
                IconButton("bold", "Bold", active: on(.boldFontMask)) { TextStyle.toggle(.boldFontMask, in: editor) }
                IconButton("italic", "Italic", active: on(.italicFontMask)) { TextStyle.toggle(.italicFontMask, in: editor) }
                IconButton("underline", "Underline", active: line(.underlineStyle)) { TextStyle.toggleLine(.underlineStyle, in: editor) }
                IconButton("strikethrough", "Strikethrough", active: line(.strikethroughStyle)) { TextStyle.toggleLine(.strikethroughStyle, in: editor) }
                Spacer(minLength: 0)
                IconButton("textformat.size.smaller", "Smaller text") { TextStyle.resize(1 / 1.1, in: editor) }; IconButton("textformat.size.larger", "Bigger text") { TextStyle.resize(1.1, in: editor) }
            }
            Choice("Capitals", shared(runs) { $0[.proCaps] as? Int ?? 0 }, [(0, "As typed"), (1, "All capitals"), (2, "Small capitals"), (3, "Title case"), (4, "Every word")]) { v in editor.style("Capitals") { $0[.proCaps] = v == 0 ? nil : v } }
            size(runs)
        } extra: {
            HStack(spacing: 0) {
                IconButton("paintbrush", "Copy style", size: 28) { editor.copyStyle() }.disabled(editor.selection.count != 1)
                IconButton("paintbrush.fill", "Paste style", size: 28) { editor.pasteStyle() }.disabled(SlideEditor.copiedStyle == nil)
            }
        }
        let fill = shared(runs) { $0[.proFill] as? ProTextFill }
        PropertyGroup("Letter colour") {
            Segments(Binding(get: { FillKind(fill ?? nil) }, set: { k in setFill(k, runs) }), [.init(.color, "Colour"), .init(.gradient, "Gradient"), .init(.cutOut, "Cut out")])
            switch FillKind(fill ?? nil) {
            case .color:
                let c = shared(runs) { ProColor($0[.foregroundColor] as? NSColor ?? .black) }
                HStack(spacing: DS.Space.s) { ColorDot("Text colour", c) { v in editor.style("Text colour") { $0[.foregroundColor] = v.ns; $0[.proFill] = nil } }; Text(c.map { "#\($0.hex)" } ?? "Several colours").font(DS.small).foregroundStyle(DS.ink3) }
            case .gradient:
                if case .gradient(let g, let all)?? = fill {
                    GradientEditor(gradient: g) { n in editor.style("Text gradient") { $0[.proFill] = ProTextFill.gradient(n, acrossSlide: all) } }
                    Toggle("Across the whole slide", isOn: Binding(get: { all }, set: { v in editor.style("Text gradient") { $0[.proFill] = ProTextFill.gradient(g, acrossSlide: v) } })).toggleStyle(.ds)
                }
            case .cutOut: Text("Letters become holes.").font(DS.small).foregroundStyle(DS.ink3)
            case .other: Text("Filled with a picture or effect from another program. It is kept as it is.").font(DS.small).foregroundStyle(DS.ink3)
            }
        }
    }
    /// Letters chosen while typing have a size of their own; the rest is about the whole box.
    @ViewBuilder private func size(_ runs: [Attributes]) -> some View {
        if editor.typing?.isPart == true {
            NumberField("Size of the chosen letters", shared(runs) { TextStyle.font($0).pointSize }, caption: "Size", in: 1...2000, digits: 1) { v in editor.style("Text size") { TextStyle.setSize(v, &$0) } }
        } else {
            let boxes = editor.selected.filter { $0.isTextBox || $0.rtf != nil }, fits = boxes.map(TextFit.init), fit = fits.dropFirst().allSatisfy { $0 == fits[0] } ? fits.first : nil
            TextFitFields(fit, shown: boxes.count == 1 ? boxes.first.map(TextFit.shown) : nil, fits: !boxes.contains(where: RichText.overflows)) { f in editor.fit(f) }
            if fit?.fills == false { Toggle("Box grows with the text", isOn: Binding(get: { editor.common(\.textScaling) == .container }, set: { v in editor.applySelected("Text fit") { $0.textScaling = v ? .container : .none; SlideEditor.settle(&$0) } })).toggleStyle(.ds) }
        }
    }
    enum FillKind: Hashable { case color, gradient, cutOut, other
        init(_ f: ProTextFill?) { switch f { case nil: self = .color; case .gradient: self = .gradient; case .cutOut: self = .cutOut; default: self = .other } }
    }
    private func setFill(_ k: FillKind, _ runs: [Attributes]) {
        let c = ProColor(runs.first?[.foregroundColor] as? NSColor ?? .white)
        editor.style("Letter colour") { a in
            switch k {
            case .color: a[.proFill] = nil
            case .gradient: a[.proFill] = ProTextFill.gradient(ProGradient(angle: 270, stops: [.init(c, 0), .init(ProColor(c.r * 0.45, c.g * 0.6, c.b * 0.8), 1)]), acrossSlide: false)
            case .cutOut: a[.proFill] = ProTextFill.cutOut
            case .other: break
            }
        }
    }

    // MARK: Place of the words
    private func spacingSummary(_ runs: [Attributes]) -> String {
        let own = runs.contains { let p = TextStyle.paragraph($0); return ![0, 1].contains(p.lineHeightMultiple) || p.lineSpacing != 0 || p.paragraphSpacing != 0 || ($0[.kern] as? Double ?? 0) != 0 }
        return own || editor.selected.contains { $0.margins != ProInsets() } ? "Changed" : "Standard"
    }
    private func lineSummary(_ runs: [Attributes]) -> String {
        let s = editor.selected, list = [s.contains { $0.lineBackground.isEnabled } ? "Bar" : nil, runs.contains { !TextStyle.paragraph($0).textLists.isEmpty } ? "List" : nil, s.contains { $0.lineTransform != .none } ? "Own breaks" : nil].compactMap { $0 }
        return list.isEmpty ? "As typed" : list.joined(separator: ", ")
    }
    @ViewBuilder private func alignment(_ runs: [Attributes]) -> some View {
        PropertyGroup("Alignment") {
            HStack(spacing: DS.Space.s) {
                Segments(Binding(get: { shared(runs) { TextStyle.paragraph($0).alignment } ?? .natural }, set: { v in editor.style("Alignment", paragraphs: true) { TextStyle.paragraph(&$0) { $0.alignment = v } } }),
                         [.init(NSTextAlignment.left, "Left", symbol: "text.alignleft"), .init(.center, "Centre", symbol: "text.aligncenter"), .init(.right, "Right", symbol: "text.alignright"), .init(.justified, "Justified", symbol: "text.justify")], iconsOnly: true, inset: 6)
                Spacer(minLength: 0)
                Segments(Binding(get: { editor.common(\.verticalAlignment) }, set: { v in if let v { editor.applySelected("Vertical alignment") { $0.verticalAlignment = v } } }),
                         [.init(ProElement.VerticalAlignment.top, "Top", symbol: "align.vertical.top"), .init(.middle, "Middle", symbol: "align.vertical.center"), .init(.bottom, "Bottom", symbol: "align.vertical.bottom")], iconsOnly: true, inset: 6)
            }
        }
    }
    @ViewBuilder private func spacing(_ runs: [Attributes]) -> some View {
        PropertyGroup("Spacing") {
            let p = { (get: @escaping (NSParagraphStyle) -> Double) in shared(runs) { get(TextStyle.paragraph($0)) } }
            Grid(horizontalSpacing: DS.Space.s, verticalSpacing: DS.Space.s) {
                GridRow {
                    NumberField("Line height", p { $0.lineHeightMultiple == 0 ? 1 : $0.lineHeightMultiple }, caption: "Lines", in: 0.2...5, step: 0.05, digits: 2, unit: "×") { v in editor.style("Line height", paragraphs: true) { TextStyle.paragraph(&$0) { $0.lineHeightMultiple = v } } }
                    NumberField("Extra space between lines", p { $0.lineSpacing }, caption: "Gap", in: 0...500, digits: 1) { v in editor.style("Line gap", paragraphs: true) { TextStyle.paragraph(&$0) { $0.lineSpacing = v } } }
                }
                GridRow {
                    NumberField("Space between letters", shared(runs) { $0[.kern] as? Double ?? 0 }, caption: "Letters", in: -100...200, digits: 1) { v in editor.style("Letter spacing") { $0[.kern] = v == 0 ? nil : v } }
                    NumberField("Space after paragraphs", p { $0.paragraphSpacing }, caption: "Paragraphs", in: 0...500, digits: 1) { v in editor.style("Paragraph spacing", paragraphs: true) { TextStyle.paragraph(&$0) { $0.paragraphSpacing = v } } }
                }
            }
        }
    }
    @ViewBuilder private var lines: some View {
        PropertyGroup("Line breaks") {
            Choice("Line breaks", editor.common(\.lineTransform), [(.none, "Lines as typed"), (.singleLine, "One line"), (.replaceReturns, "Join lines with…"), (.wordPerLine, "One word per line"), (.characterPerLine, "One letter per line")]) { v in editor.applySelected("Line breaks") { $0.lineTransform = v; if v == .replaceReturns, $0.raw.at(1, 13)?.has(11) != true { $0.lineDelimiter = "  •  " } } }
            if editor.common(\.lineTransform) == .replaceReturns { TypedField("Between lines", editor.common(\.lineDelimiter) ?? "") { v in editor.applySelected("Line separator") { $0.lineDelimiter = v } } }
        }
    }
    private var margins: some View {
        PropertyGroup("Margins") {
            Grid(horizontalSpacing: DS.Space.s, verticalSpacing: DS.Space.s) {
                GridRow { margin("Left", \.left); margin("Right", \.right) }
                GridRow { margin("Top", \.top); margin("Bottom", \.bottom) }
            }
        }
    }
    private func margin(_ t: String, _ k: WritableKeyPath<ProInsets, Double>) -> some View { NumberField("\(t) margin", editor.common { $0.margins[keyPath: k] }, caption: t, in: 0...2000, digits: 1) { v in editor.applySelected("Margins") { $0.margins[keyPath: k] = v; SlideEditor.settle(&$0) } } }

    // MARK: Outline, shadow, bar behind the lines
    @ViewBuilder private func decoration(_ runs: [Attributes]) -> some View {
        let width = shared(runs) { $0[.strokeWidth] as? Double ?? 0 }
        SwitchGroup("Letter outline", runs.contains { ($0[.strokeWidth] as? Double ?? 0) != 0 }) { on in editor.style("Letter outline") { $0[.strokeWidth] = on ? -3.0 : nil; if on, $0[.strokeColor] == nil { $0[.strokeColor] = NSColor(srgbRed: 0, green: 0, blue: 0, alpha: 1) } } } content: {
            HStack(spacing: DS.Space.s) {
                ColorDot("Outline colour", shared(runs) { ProColor($0[.strokeColor] as? NSColor ?? .black) }) { c in editor.style("Outline colour") { $0[.strokeColor] = c.ns } }
                NumberField("Thickness", width.map(abs), caption: "Thickness", in: 0.1...50, step: 0.5, digits: 1, unit: "%") { v in editor.style("Outline thickness") { $0[.strokeWidth] = ($0[.strokeWidth] as? Double ?? -1) > 0 ? v : -v } }
            }
            Toggle("Outline only", isOn: Binding(get: { (width ?? 0) > 0 }, set: { v in editor.style("Outline only") { let w = abs($0[.strokeWidth] as? Double ?? 3); $0[.strokeWidth] = v ? w : -w } })).toggleStyle(.ds)
        }
        SwitchGroup("Text shadow", editor.common(\.textShadowEnabled) ?? true) { on in editor.applySelected("Text shadow") { if on, $0.textShadow.opacity == 0 { $0.textShadow = ProShadow() }; $0.textShadowEnabled = on } } content: {
            ShadowEditor(shadow: editor.selected.first?.textShadow ?? ProShadow()) { s in editor.applySelected("Text shadow") { $0.textShadow = s } }
        }
    }
    @ViewBuilder private var bar: some View {
        let line = editor.selected.first?.lineBackground ?? ProLineBackground()
        SwitchGroup("Bar behind the lines", editor.common(\.lineBackground.isEnabled) ?? true) { on in editor.applySelected("Bar behind the lines") { $0.lineBackground.isEnabled = on; if on, !$0.fillEnabled { $0.fillEnabled = true; $0.fill(with: ProColor(0, 0, 0, 0.6)) } } } content: {
            HStack(spacing: DS.Space.s) {
                ColorDot("Bar colour", editor.selected.first?.fillColor) { c in editor.applySelected("Bar colour") { $0.fillEnabled = true; $0.fill(with: c) } }
                Choice("Bar width", line.style, [(.lineWidth, "As wide as each line"), (.longestLine, "As wide as the longest line"), (.fullWidth, "As wide as the box")]) { v in editor.applySelected("Bar width") { $0.lineBackground.style = v } }
            }
            Grid(horizontalSpacing: DS.Space.s, verticalSpacing: DS.Space.s) {
                GridRow { bar("Wider", \.addedWidth); bar("Taller", \.addedHeight) }
                GridRow { bar("Shift X", \.shiftX); bar("Shift Y", \.shiftY) }
            }
        }
    }
    private func bar(_ t: String, _ k: WritableKeyPath<ProLineBackground, Double>) -> some View { NumberField(t, editor.common { $0.lineBackground[keyPath: k] }, caption: t, in: -1000...1000, digits: 1) { v in editor.applySelected("Bar behind the lines") { $0.lineBackground[keyPath: k] = v } } }

    @ViewBuilder private var scrolling: some View {
        let s = editor.selected.first?.scroller ?? ProScroller()
        let change = { (f: @escaping (inout ProScroller) -> Void) in editor.applySelected("Scrolling") { f(&$0.scroller) } }
        SwitchGroup("Scrolling", editor.common(\.scroller.isEnabled) ?? true) { on in change { $0.isEnabled = on; if on, $0.rate == 0 { $0.rate = 0.5 } } } content: {
            Choice("Direction", s.direction, [(.left, "To the left"), (.right, "To the right"), (.up, "Up"), (.down, "Down")]) { v in change { $0.direction = v } }
            Field("Speed") { SlimSlider("Speed", value: Binding(get: { s.rate }, set: { v in change { $0.rate = (v * 100).rounded() / 100 } }), in: 0.05...1).frame(width: 130) }
            Toggle("Repeat", isOn: Binding(get: { s.repeats }, set: { v in change { $0.repeats = v } })).toggleStyle(.ds)
            if s.repeats { NumberField("Gap between repeats", s.gap * 100, caption: "Gap between repeats", in: 0...300, unit: "%") { v in change { $0.gap = v / 100 } } }
            Toggle("Start outside the box", isOn: Binding(get: { s.startsOffScreen }, set: { v in change { $0.startsOffScreen = v } })).toggleStyle(.ds)
            HStack(spacing: DS.Space.s) { NumberField("Fade in", s.fadeStart * 100, caption: "Fade in", in: 0...50, unit: "%") { v in change { $0.fadeStart = v / 100 } }; NumberField("Fade out", s.fadeEnd * 100, caption: "Fade out", in: 0...50, unit: "%") { v in change { $0.fadeEnd = v / 100 } } }
        }
    }
}

private struct LeavingKey: EnvironmentKey { static let defaultValue = PassthroughSubject<Void, Never>() }
extension EnvironmentValues {
    /// See `SlideEditor.leaving`.
    var leaving: PassthroughSubject<Void, Never> { get { self[LeavingKey.self] } set { self[LeavingKey.self] = newValue } }
}
/// A short text that is applied on Return, when the field is left, or when other objects are about to be chosen.
struct TypedField: View {
    let label: String, value: String, set: (String) -> Void
    @State private var text = ""
    @FocusState private var focused: Bool
    @Environment(\.leaving) private var leaving
    init(_ label: String, _ value: String, set: @escaping (String) -> Void) { self.label = label; self.value = value; self.set = set }
    private func commit() { if text != value { set(text) } }
    var body: some View {
        TextField(label, text: $text).dsField().focused($focused).onSubmit(commit).help(label).accessibilityLabel(label)
            .onAppear { text = value }.onChange(of: value) { text = value }.onChange(of: focused) { if !focused { commit() } }
            // The text goes back at once, so that it is never taken for the name of the next object.
            .onReceive(leaving) { commit(); text = value }
    }
}

struct ListControls: View {
    @ObservedObject var editor: SlideEditor
    let runs: [TextStyle.Attributes]
    private static let titles = ["Boxes", "Checks", "Circles", "Diamonds", "Dots", "Dashes", "Squares", "1  2  3", "a  b  c", "A  B  C", "i  ii  iii", "I  II  III"]
    private func parts(_ l: NSTextList) -> (Int, String, String) {
        let f = l.markerFormat.rawValue
        guard let i = RichText.listFormats.firstIndex(where: { f.contains($0.0.rawValue) }) else { return (-1, "", "") }
        let p = f.components(separatedBy: RichText.listFormats[i].0.rawValue); return (i, p.first ?? "", p.count > 1 ? p[1] : "")
    }
    private func put(_ i: Int, _ before: String, _ after: String, _ start: Int) { let f = NSTextList.MarkerFormat(before + RichText.listFormats[i].0.rawValue + after); editor.style("List", paragraphs: true) { TextStyle.setList(f, start: start, &$0) } }
    var body: some View {
        let list = runs.lazy.compactMap { TextStyle.paragraph($0).textLists.last }.first
        SwitchGroup("List", list != nil) { on in if on { put(4, "", "", 1) } else { editor.style("List", paragraphs: true) { TextStyle.setList(nil, &$0) } } } content: {
            if let list {
                let p = parts(list), start = max(1, list.startingItemNumber)
                Choice("Marker", p.0, Self.titles.enumerated().map { ($0, $1) }) { i in put(i, i > 6 && p.0 <= 6 ? "" : p.1, i > 6 && p.0 <= 6 ? "." : i <= 6 ? "" : p.2, start) }
                if p.0 > 6 {
                    HStack(spacing: DS.Space.s) { TypedField("Before", p.1) { put(p.0, $0, p.2, start) }; TypedField("After", p.2) { put(p.0, p.1, $0, start) }; NumberField("First number", Double(start), caption: "From", in: 1...9999) { put(p.0, p.1, p.2, Int($0)) } }
                }
            }
        }
    }
}

/// Words that come from somewhere else while the slide is on air.
struct LinkControls: View {
    @ObservedObject var editor: SlideEditor
    @MainActor static func summary(_ e: SlideEditor) -> String { let all = e.selected.map { $0.textLink == nil ? "Off" : LinkKind($0)?.title ?? "Unknown source" }; return Set(all).count > 1 ? "Several" : all.first ?? "Off" }
    private func link(_ k: LinkKind?, _ target: ProReference? = nil) {
        editor.applySelected("Live text") { e in
            let was = LinkKind(e)
            guard let k else { e.textLink = nil; return }
            e.textLink = k.link(target: target)
            // A placeholder, so the box can be seen and styled; words of the user's own stay.
            let old = RichText.styled(e), sample = target.map { k == .element ? $0.name : k.sample } ?? k.sample
            if old.length == 0 || old.string == was?.sample { RichText.store(NSAttributedString(string: sample, attributes: RichText.baseAttributes(e)), in: &e) }
        }
    }
    private func change(_ f: @escaping (inout WireMessage) -> Void) { editor.applySelected("Live text") { if var l = $0.textLink { f(&l); $0.textLink = l } } }
    var body: some View {
        let raw = editor.common(\.textLink) ?? nil, kind = raw.flatMap(LinkKind.init)
        VStack(alignment: .leading, spacing: DS.Space.m) {
            Choice("Live source", current: raw == nil ? "None" : kind?.title ?? "Source this app does not know") {
                Button { link(nil) } label: { if raw == nil { Label("None", systemImage: "checkmark") } else { Text("None") } }
                ForEach(LinkKind.menu, id: \.0) { m in Section(m.0) { ForEach(m.1) { k in
                    Button { link(k, k == .timer ? timers.first : k == .element ? others.first : nil) } label: { if k == kind { Label(k.title, systemImage: "checkmark") } else { Text(k.title) } }.disabled(k == .timer && timers.isEmpty || k == .element && others.isEmpty)
                } } }
            }
            if raw != nil, kind == nil { Text("The link is kept, and the stored words are shown.").font(DS.small).foregroundStyle(DS.ink3) }
            if let raw, let kind {
                switch kind {
                case .timer: target("Timer", ProReference(raw.message(3)), timers) { link(.timer, $0) }
                case .element: target("Object", ProReference(raw.message(2)), others) { link(.element, $0) }
                case .clock:
                    let f = raw.at(4, 5), set = { (n: Int, v: Int?) in change { $0.edit([4, 5]) { $0.set(n, int: v) } } }
                    Choice("Date", f?.int(2) ?? 0, [(0, "No date"), (1, "Short date"), (2, "Medium date"), (3, "Long date"), (4, "Full date")]) { set(2, $0 == 0 ? nil : $0) }
                    Choice("Time", f?.int(3) ?? 0, [(0, "No time"), (1, "Hours and minutes"), (2, "With seconds")]) { set(3, $0 == 0 ? nil : $0) }
                    Toggle("24 hours", isOn: Binding(get: { f?.bool(4) ?? false }, set: { set(4, $0 ? 1 : nil) })).toggleStyle(.ds)
                default: EmptyView()
                }
            }
        }
    }
    private var timers: [ProReference] { editor.context.workspace.timers.items.map { ProReference(id: $0.id.uuidString, name: $0.name) } }
    private var others: [ProReference] { editor.elements.filter { !editor.selection.contains($0.id) && $0.isTextBox }.map { ProReference(id: $0.id, name: $0.title) } }
    private func target(_ label: String, _ now: ProReference, _ list: [ProReference], _ set: @escaping (ProReference) -> Void) -> some View {
        let found = now.find(in: list, id: \.id, name: \.name)
        return Choice(label, current: found?.name ?? (now.name.isEmpty ? "Choose…" : "\(now.name) (not found)")) { ForEach(list, id: \.id) { r in Button { set(r) } label: { if r == found { Label(r.name, systemImage: "checkmark") } else { Text(r.name) } } } }
    }
}
extension ProReference { init(_ m: WireMessage?) { self.init(id: m?.message(1)?.string(1) ?? "", name: m?.string(2) ?? "") } }
