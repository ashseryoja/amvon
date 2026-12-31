import AppKit
import SwiftUI
import Core
import ProFormat
import Render

/// How verses look, in a window over the page: a verse as people will see it, the two boxes on it, and the style of the chosen one.
struct BibleLookSheet: View {
    @ObservedObject var bible: BibleModel
    @ObservedObject var look: BibleLook
    let size: CGSize
    @StateObject private var isLive: Part<Bool>
    /// No box has handles: Escape or a click beside them let go of it.
    @State private var letsGo = false
    init(_ b: BibleModel, fitting s: CGSize) {
        bible = b; look = b.look; size = CGSize(width: min(1480, max(880, s.width - 48)), height: min(940, max(560, s.height - 24)))
        _isLive = StateObject(wrappedValue: Part(b.model.context.live) { $0.slide?.fits == true })
    }
    private var hasReference: Bool { bible.options.reference != .none }
    static let side = 320.0

    var body: some View {
        let spot = look.trial == .chosen ? bible.spot : bible.extreme(longest: look.trial == .longest), sample = bible.slides.sample(spot)
        VStack(spacing: 0) {
            HStack(spacing: DS.Space.l) {
                Text("Bible look").font(DS.display(17)).accessibilityAddTraits(.isHeader)
                Segments(Binding { look.isOwn } set: { look.use($0) }, [.init(false, "Style of the screen"), .init(true, "Own look")])
                Spacer(minLength: 0)
                IconMenu("ellipsis", "More") {
                    if let open = bible.model.context.editSlide { Button("Open in slide editor…") { bible.editsLook = false; look.openEditor(open) }.disabled(!look.isOwn); Divider() }
                    Button("Start over") { look.startOver() }.disabled(!look.isOwn)
                }
                Button("Done") { bible.editsLook = false }.buttonStyle(.ds(.primary)).keyboardShortcut(.cancelAction).help("Changes are kept as you make them (Esc)")
            }.padding(.horizontal, DS.Space.xl).frame(height: 60)
            Hairline()
            HStack(spacing: 0) {
                VStack(spacing: DS.Space.l) {
                    Group { if look.isOwn { canvas(sample?.slide) } else if let s = sample?.slide { SlideThumbnail(s, width: 960).dsCard().accessibilityLabel("How the verse will look") } }.frame(maxWidth: .infinity, maxHeight: .infinity)
                    HStack(spacing: DS.Space.m) {
                        Segments($look.trial, BibleLook.Trial.allCases.map { .init($0, $0.title) }).help("The verse the look is tried on, from the open chapter")
                        Text(bible.title(spot)).foregroundStyle(DS.ink2).lineLimit(1)
                        if let n = sample?.parts, n > 1 { Text("takes \(n) slides").foregroundStyle(DS.ink3).lineLimit(1) }
                        Spacer(minLength: 0)
                        if isLive.value { HStack(spacing: 6) { Circle().fill(DS.live).frame(width: 7, height: 7); Text("On the screen, changes show at once").lineLimit(1) }.font(DS.small).foregroundStyle(DS.ink3) }
                    }
                }.padding(DS.Space.xl)
                Hairline(vertical: true)
                ScrollView { VStack(alignment: .leading, spacing: DS.Space.m) {
                    if look.isOwn { controls(sample?.slide) } else { Text("Verses look the way songs do on each screen. Choose “Own look” to style the verse and the reference apart from each other.").font(DS.small).foregroundStyle(DS.ink3).fixedSize(horizontal: false, vertical: true) }
                }.padding(DS.Space.xl) }.frame(width: Self.side)
            }
        }.frame(width: size.width, height: size.height).background(DS.panel).background(DS.bg).background(QuitsAnyway()).background(WindowUndo { [undo = look.undo] in undo.lists }).overlay { NoticeView(bible.model.context.ui.notices) }.tint(DS.ink).foregroundStyle(DS.ink).font(DS.body).preferredColorScheme(.dark)
            .onDisappear { look.trial = .chosen }.onChange(of: look.part) { letsGo = false }
    }

    /// The boxes stand for the words, which are drawn as on the screen: with every text, and as big as they really get.
    private func canvas(_ sample: ProSlide?) -> some View {
        let shown = Binding<ProSlide> {
            var s = look.slide ?? ProSlide(size: look.size); let parts = ScriptureLook.Part.allCases.filter { $0 == .verse || hasReference }.map(\.box)
            s.elements.removeAll { !($0.isTextBox && parts.contains($0.name)) }; return s
        } set: { new in
            guard var s = look.slide else { return }
            for e in new.elements { if let i = s.elements.firstIndex(where: { $0.id == e.id }), s.elements[i].frame != e.frame { s.elements[i].frame = e.frame } }
            look.change(s, "Place", goesOn: true)
        }
        return SlideBoxes(slide: shown, selected: Binding { letsGo ? nil : look.element(look.part)?.id } set: { id in letsGo = id == nil; if let p = ScriptureLook.Part.allCases.first(where: { look.element($0)?.id == id }) { look.part = p } }, isLive: isLive.value, picture: sample, width: 960)
            .help("Drag a box to move it, or its corner to change the size")
    }
    @ViewBuilder private func controls(_ sample: ProSlide?) -> some View {
        Segments($look.part, ScriptureLook.Part.allCases.map { .init($0, $0.title) })
        if look.part == .reference {
            Toggle("Show the reference", isOn: Binding { hasReference } set: { look.option("Reference", \.reference).wrappedValue = $0 ? .box : .none }).toggleStyle(.ds).frame(minHeight: DS.Height.control)
            if hasReference { Toggle("Name of the translation", isOn: look.option("Name of the translation", \.addsTranslation)).toggleStyle(.ds).frame(minHeight: DS.Height.control) }
        }
        if look.part == .verse || hasReference, let e = look.element(look.part) { style(e, look.part, sample?.elements.first { $0.isTextBox && ($0.name == Theming.reference) == (look.part == .reference) }) }
    }
    @ViewBuilder private func style(_ e: ProElement, _ p: ScriptureLook.Part, _ words: ProElement?) -> some View {
        let s = ScriptureLook.style(e)
        FontPicker(s.family, sample: bible.first?.bible.books.first?.name ?? "") { f in look.edit(p, "Font") { ScriptureLook.setFont(&$0, family: f) } }
        HStack(spacing: DS.Space.s) {
            Segments(Binding { [.left, .right].contains(s.alignment) ? s.alignment : .center } set: { v in look.edit(p, "Alignment") { ScriptureLook.setParagraph(&$0) { $0.alignment = v } } }, [.init(.left, "Left", symbol: "text.alignleft"), .init(.center, "Centre", symbol: "text.aligncenter"), .init(.right, "Right", symbol: "text.alignright")], iconsOnly: true)
            Spacer(minLength: 0)
            IconButton("bold", "Bold", active: s.bold) { look.edit(p, "Bold") { ScriptureLook.setFont(&$0, bold: !s.bold) } }
            IconButton("italic", "Italic", active: s.italic) { look.edit(p, "Italic") { ScriptureLook.setFont(&$0, italic: !s.italic) } }
            ColorDot("Text colour", s.color) { c in look.edit(p, "Text colour", goesOn: true) { ScriptureLook.setColor(&$0, c) } }
        }
        SectionLabel("Size").padding(.top, DS.Space.s)
        TextFitFields(TextFit(e), shown: words.map(TextFit.shown), fits: words.map { !RichText.overflows($0) } ?? true) { f in look.edit(p, "Size", goesOn: true) { TextFit.edit(&$0, f) } }
        if p == .verse, TextFit(e).least != nil { Text("A verse that does not fit goes on the next slide.").font(DS.small).foregroundStyle(DS.ink3).fixedSize(horizontal: false, vertical: true) }
        SectionLabel("Style").padding(.top, DS.Space.s)
        if p == .verse { Field("Line height") { HStack(spacing: DS.Space.m) {
            SlimSlider("Line height", value: Binding { min(2, max(0.6, s.lines)) } set: { v in look.edit(p, "Line height", goesOn: true) { ScriptureLook.setParagraph(&$0) { $0.lineHeightMultiple = (v * 20).rounded() / 20 } } }, in: 0.6...2).frame(width: 96)
            NumberField("Line height", s.lines, in: 0.2...5, digits: 2, width: 62) { v in look.edit(p, "Line height", goesOn: true) { ScriptureLook.setParagraph(&$0) { $0.lineHeightMultiple = v } } }
        } } }
        Toggle("Capitals", isOn: Binding { s.capitals } set: { v in look.edit(p, "Capitals") { ScriptureLook.setCapitals(&$0, v) } }).toggleStyle(.ds).frame(minHeight: DS.Height.control)
        Toggle("Shadow", isOn: Binding { e.textShadowEnabled } set: { v in look.edit(p, "Shadow") { ScriptureLook.setShadow(&$0, v) } }).toggleStyle(.ds).frame(minHeight: DS.Height.control)
        HStack(spacing: DS.Space.m) {
            Toggle("Bar behind the text", isOn: Binding { e.fillEnabled } set: { v in look.edit(p, "Bar behind the text") { $0.fillEnabled = v; if v, $0.fillColor == nil { $0.fillColor = ProColor(0, 0, 0, 0.6) } } }).toggleStyle(.ds)
            if e.fillEnabled { ColorDot("Colour of the bar", e.fillColor ?? .black) { c in look.edit(p, "Colour of the bar", goesOn: true) { $0.fillColor = c } } }
        }.frame(minHeight: DS.Height.control)
        SectionLabel("Place").padding(.top, DS.Space.s)
        Field("In its box") {
            Segments(Binding { e.verticalAlignment } set: { v in look.edit(p, "Alignment") { $0.verticalAlignment = v } }, [.init(.top, "At the top", symbol: "align.vertical.top"), .init(.middle, "In the middle", symbol: "align.vertical.center"), .init(.bottom, "At the bottom", symbol: "align.vertical.bottom")], iconsOnly: true)
        }
        HStack(spacing: DS.Space.s) {
            side("X", "Left", e.frame.x) { v in look.edit(p, "Place", goesOn: true) { $0.frame.x = v } }; side("Y", "Top", e.frame.y) { v in look.edit(p, "Place", goesOn: true) { $0.frame.y = v } }
            side("W", "Width", e.frame.width) { v in look.edit(p, "Size of the box", goesOn: true) { $0.frame.width = max(20, v) } }; side("H", "Height", e.frame.height) { v in look.edit(p, "Size of the box", goesOn: true) { $0.frame.height = max(20, v) } }
        }
        Field("Both boxes") { Choice("Moves the verse and the reference", current: "Move to", look: .pill) { ForEach(ScriptureLook.Place.allCases, id: \.self) { l in Button(l.title) { look.arrange(l) } } }.fixedSize() }
    }
    private func side(_ t: String, _ name: String, _ v: Double, _ set: @escaping (Double) -> Void) -> some View {
        VStack(alignment: .leading, spacing: 2) { Text(t).font(DS.caption).foregroundStyle(DS.ink3).accessibilityHidden(true); NumberField(name, v, in: -20000...20000, set: set) }
    }
}

// MARK: Pieces
/// A window over the page normally keeps the app from quitting. Here nothing would be lost. No field has the keys at first.
private struct QuitsAnyway: NSViewRepresentable {
    final class Finder: NSView { override func viewDidMoveToWindow() {
        guard let w = window else { return }
        w.preventsApplicationTerminationWhenModal = false
        DispatchQueue.main.async { w.makeFirstResponder(nil) } // otherwise the first number would take the keys
    } }
    func makeNSView(context: Context) -> Finder { Finder() }
    func updateNSView(_ v: Finder, context: Context) {}
}
