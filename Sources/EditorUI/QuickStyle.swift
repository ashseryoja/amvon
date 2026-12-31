import AppKit
import Core
import ProFormat
import Render
import SwiftUI

/// Restyles the words of many slides at once, without opening the editor.
@MainActor final class QuickStyleModel: ObservableObject {
    let context: AppContext, doc: PresentationDocument, picked: [String]
    @Published var whole: Bool { didSet { if whole != oldValue { commit(); reload() } } }
    /// Name of the text boxes to change; nil means every text box.
    @Published var box: String? { didSet { if box != oldValue { commit() } } }
    /// The first of the slides, already showing a change that is still being dragged.
    @Published private(set) var slide: ProSlide?
    @Published private(set) var tight = 0
    private var pending: [(name: String, change: (inout ProElement) -> Void)] = [], poll: Timer?

    init(_ c: AppContext, _ d: PresentationDocument) {
        context = c; doc = d; let sel = c.documents.selectedCues
        picked = d.content.cues.map(\.id).filter(sel.contains); whole = picked.isEmpty; reload()
    }
    private func includes(_ c: ProCue) -> Bool { whole || picked.contains(c.id) }
    private var slides: [ProSlide] { doc.content.cues.filter(includes).compactMap(\.slide) }
    func matches(_ e: ProElement) -> Bool { e.isTextBox && (box == nil || e.name == box) }
    /// Names shared by text boxes, for “only the translation”.
    var names: [String] { var seen: [String] = []; for s in slides { for e in s.elements where e.isTextBox && !e.name.isEmpty && !seen.contains(e.name) { seen.append(e.name) } }; return seen }
    var sample: ProElement? { slide?.elements.first(where: matches) }
    var runs: [TextStyle.Attributes] { sample.map { e in let t = RichText.styled(e); var out: [TextStyle.Attributes] = []; t.enumerateAttributes(in: t.fullRange) { a, _, _ in out.append(a) }; return out.isEmpty ? [RichText.baseAttributes(e)] : out } ?? [] }
    func reload() {
        slide = slides.first { $0.elements.contains(where: matches) } ?? slides.first
        tight = slides.filter { $0.elements.contains { !$0.isHidden && RichText.overflows($0) } }.count
    }
    func change(_ name: String, _ f: @escaping (inout ProElement) -> Void) {
        if var s = slide { Self.apply(f, to: &s, where: matches); slide = s }
        if pending.last?.name == name { pending.removeLast() }; pending.append((name, f))
        guard NSEvent.pressedMouseButtons != 0 else { commit(); return }
        // One undo step per drag: the file changes when the mouse button is let go.
        if poll == nil { let t = Timer(timeInterval: 0.05, repeats: true) { [weak self] _ in MainActor.assumeIsolated { if NSEvent.pressedMouseButtons == 0 { self?.commit() } } }; RunLoop.main.add(t, forMode: .common); poll = t }
    }
    func style(_ name: String, paragraphs: Bool = false, _ f: @escaping (inout TextStyle.Attributes) -> Void) { change(name) { SlideEditor.restyle(&$0, f); SlideEditor.settle(&$0) } }
    func fit(_ f: @escaping (inout TextFit) -> Void) { change("Text size") { TextFit.edit(&$0, f); SlideEditor.settle(&$0) } }
    private static func apply(_ f: (inout ProElement) -> Void, to s: inout ProSlide, where matches: (ProElement) -> Bool) {
        var l = s.elements; for i in l.indices where matches(l[i]) && !l[i].isLocked { f(&l[i]) }; if l != s.elements { s.elements = l }
    }
    func commit() {
        poll?.invalidate(); poll = nil; guard !pending.isEmpty else { return }
        let all = pending; pending = []
        doc.step(all.last!.name) { p in for i in p.cues.indices where includes(p.cues[i]) { if var s = p.cues[i].slide { let old = s; for c in all { Self.apply(c.change, to: &s, where: matches) }; if s != old { p.cues[i].slide = s } } } }
        reload()
    }
    func apply(theme: ProSlide) { commit(); Themes.apply(theme, to: doc, cues: whole ? nil : picked); reload() }
}

struct QuickStyleButton: View {
    let context: AppContext
    @ObservedObject private var ui: UIRegistry
    @ObservedObject private var documents: DocumentStore
    @State private var open = false
    init(_ c: AppContext) { context = c; ui = c.ui; documents = c.documents }
    var body: some View {
        if ui.mode == "show", let d = documents.current, !d.content.cues.isEmpty {
            IconButton("textformat.alt", "Quick text style", active: open) { open = true }.popover(isPresented: $open, arrowEdge: .bottom) { QuickStylePanel(QuickStyleModel(context, d)) }
        }
    }
}
struct QuickStylePanel: View {
    @StateObject private var model: QuickStyleModel
    init(_ m: @autoclosure @escaping () -> QuickStyleModel) { _model = StateObject(wrappedValue: m()) }
    private func shared<T: Equatable>(_ get: (TextStyle.Attributes) -> T) -> T? { let v = model.runs.map(get); return v.dropFirst().allSatisfy { $0 == v[0] } ? v.first : nil }

    var body: some View {
        VStack(spacing: 0) {
            VStack(alignment: .leading, spacing: DS.Space.m) {
                if !model.picked.isEmpty { Segments($model.whole, [.init(false, model.picked.count == 1 ? "1 slide" : "\(model.picked.count) slides"), .init(true, "Whole presentation")]) } else { Text("Whole presentation").font(DS.display(13)) }
                if let s = model.slide { SlidePicture(slide: s, width: 270, media: model.context.workspace.mediaURL).dsCard() }
                if model.tight > 0 { Label(model.tight == 1 ? "Text does not fit on 1 slide" : "Text does not fit on \(model.tight) slides", systemImage: "exclamationmark.triangle").font(DS.small).foregroundStyle(DS.warn) }
            }.padding(DS.Space.l)
            Hairline()
            if model.sample == nil && model.box == nil { Text("There is no text on these slides.").font(DS.small).foregroundStyle(DS.ink3).padding(DS.Space.xl) } else {
                ScrollView { controls.padding(DS.Space.l) }
            }
        }.frame(width: 302, height: 620).foregroundStyle(DS.ink).font(DS.body).preferredColorScheme(.dark).onDisappear { model.commit() }
    }
    @ViewBuilder private var controls: some View {
        let names = model.names, family = shared(TextStyle.family), missing = model.runs.contains { $0[.proMissingFont] != nil }
        VStack(alignment: .leading, spacing: DS.Space.xl) {
            PropertyGroup("Text") {
                if names.count > 1 { Choice("Text boxes", Optional(model.box), [(nil, "Every text box")] + names.map { (Optional($0), $0) }) { model.box = $0; model.reload() } }
                FontPicker(family, isMissing: missing) { f in model.style("Font") { TextStyle.setFamily(f, &$0) } }
                let faces = family.map(FontList.faces) ?? []
                Choice("Style", missing ? nil : shared { TextStyle.font($0).fontName }, faces.map { ($0.name, $0.title) }) { n in model.style("Font style") { TextStyle.setFace(n, &$0) } }.disabled(faces.isEmpty || missing)
                TextFitFields(model.sample.map(TextFit.init), shown: model.sample.map(TextFit.shown)) { f in model.fit(f) }
                HStack(spacing: DS.Space.s) {
                    ColorDot("Text colour", shared { ProColor($0[.foregroundColor] as? NSColor ?? .black) }) { v in model.style("Text colour") { $0[.foregroundColor] = v.ns; $0[.proFill] = nil } }
                    Choice("Capitals", shared { $0[.proCaps] as? Int ?? 0 }, [(0, "As typed"), (1, "All capitals"), (2, "Small capitals"), (3, "Title case"), (4, "Every word")]) { v in model.style("Capitals") { $0[.proCaps] = v == 0 ? nil : v } }
                }
                HStack(spacing: DS.Space.s) {
                    Segments(Binding(get: { shared { TextStyle.paragraph($0).alignment } ?? .natural }, set: { v in model.style("Alignment", paragraphs: true) { TextStyle.paragraph(&$0) { $0.alignment = v } } }),
                             [.init(NSTextAlignment.left, "Left", symbol: "text.alignleft"), .init(.center, "Centre", symbol: "text.aligncenter"), .init(.right, "Right", symbol: "text.alignright")], iconsOnly: true)
                    Spacer(minLength: 0)
                    Segments(Binding(get: { model.sample?.verticalAlignment }, set: { v in if let v { model.change("Vertical alignment") { $0.verticalAlignment = v } } }),
                             [.init(ProElement.VerticalAlignment.top, "Top", symbol: "align.vertical.top"), .init(.middle, "Middle", symbol: "align.vertical.center"), .init(.bottom, "Bottom", symbol: "align.vertical.bottom")], iconsOnly: true)
                }
            }
            Hairline()
            let width = shared { $0[.strokeWidth] as? Double ?? 0 }
            SwitchGroup("Letter outline", (width ?? 1) != 0) { on in model.style("Letter outline") { $0[.strokeWidth] = on ? -3.0 : nil; if on, $0[.strokeColor] == nil { $0[.strokeColor] = NSColor(srgbRed: 0, green: 0, blue: 0, alpha: 1) } } } content: {
                HStack(spacing: DS.Space.s) {
                    ColorDot("Outline colour", shared { ProColor($0[.strokeColor] as? NSColor ?? .black) }) { c in model.style("Outline colour") { $0[.strokeColor] = c.ns } }
                    NumberField("Thickness", width.map(abs), caption: "Thickness", in: 0.1...50, step: 0.5, digits: 1, unit: "%") { v in model.style("Outline thickness") { $0[.strokeWidth] = ($0[.strokeWidth] as? Double ?? -1) > 0 ? v : -v } }
                }
            }
            SwitchGroup("Text shadow", model.sample?.textShadowEnabled ?? false) { on in model.change("Text shadow") { if on, $0.textShadow.opacity == 0 { $0.textShadow = ProShadow() }; $0.textShadowEnabled = on } } content: {
                ShadowEditor(shadow: model.sample?.textShadow ?? ProShadow()) { s in model.change("Text shadow") { $0.textShadow = s } }
            }
            Hairline()
            PropertyGroup("Theme") { ThemeButton(context: model.context, scopes: [model.whole ? "For the whole presentation" : "For the chosen slides"]) { s, _ in model.apply(theme: s) } }
        }
    }
}
