import AppKit
import Core
import ProFormat
import Render

/// The slide behind the look of Bible verses: a box for the words and one for the reference, each with a style of its own.
enum ScriptureLook {
    enum Part: String, CaseIterable, Sendable { case verse, reference
        var box: String { self == .verse ? Theming.verse : Theming.reference }
        var title: String { self == .verse ? "Verse" : "Reference" }
    }
    /// Where both boxes stand.
    enum Place: CaseIterable, Sendable { case whole, upper, lower
        var title: String { switch self { case .whole: "Whole screen"; case .upper: "Upper part"; case .lower: "Lower part" } }
        func frames(_ s: ProSize) -> (verse: ProRect, reference: ProRect) {
            func r(_ y: Double, _ h: Double) -> ProRect { ProRect((s.width * 0.0625).rounded(), (s.height * y).rounded(), (s.width * 0.875).rounded(), (s.height * h).rounded()) }
            return switch self { case .whole: (r(0.08, 0.7), r(0.81, 0.11)); case .upper: (r(0.05, 0.3), r(0.36, 0.07)); case .lower: (r(0.58, 0.28), r(0.875, 0.075)) }
        }
    }

    /// What a new look starts with: the fonts, colours and place of the screen's style, so nothing jumps, only with the reference in a box of its own.
    static func standard(on size: ProSize, like style: ProSlide?) -> ProSlide {
        let place = Place.whole.frames(size)
        var b = DeckBuilder(theme: style); b.fits = true; if style == nil { b.size = size }
        var s = b.cue([.init(Theming.verse, "Verse", frame: place.verse, fontSize: 90 * b.size.height / 1080)]).slide!
        guard let i = s.elements.firstIndex(where: \.isTextBox) else { return s }
        var v = s.elements[i], r = v; r.id = newProID()
        v.name = Theming.verse; r.name = Theming.reference; setText(&v, "Verse"); setText(&r, "Reference")
        if style == nil { r.frame = place.reference } else {
            let f = v.frame; v.frame = ProRect(f.x, f.y, f.width, (f.height * 0.8).rounded()); r.frame = ProRect(f.x, (f.y + f.height * 0.83).rounded(), f.width, (f.height * 0.17).rounded())
        }
        setFont(&r, size: (min(self.style(v).size * 0.55, r.frame.height * 0.7)).rounded())
        v.frame = whole(v.frame); r.frame = whole(r.frame)
        s.elements[i] = v; s.elements.insert(r, at: i + 1)
        return repaired(s, on: size)
    }
    /// After the slide editor: both boxes must be there, and shapes are marked as part of the look, so they never double.
    static func repaired(_ s: ProSlide, on size: ProSize) -> ProSlide {
        var s = s, l = s.elements
        for p in Part.allCases where !l.contains(where: { $0.isTextBox && $0.name == p.box }) {
            if let i = l.firstIndex(where: { e in e.isTextBox && !Part.allCases.contains { $0.box == e.name } }) { l[i].name = p.box } else {
                let k = Place.whole.frames(s.size), words = p == .verse ? 90.0 : 48.0
                l.append(DeckBuilder().element(.init(p.box, p.title, frame: p == .verse ? k.verse : k.reference, fontSize: words * s.size.height / 1080)))
            }
        }
        for i in l.indices { if l[i].isTextBox { if RichText.plain(l[i]).isEmpty { setText(&l[i], "Verse") } } else { l[i].raw.set(4, int: 1) } }
        s.elements = l; s.notesRTF = nil
        return s
    }
    private static func whole(_ r: ProRect) -> ProRect { ProRect(r.x.rounded(), r.y.rounded(), r.width.rounded(), r.height.rounded()) }
    static func index(_ p: Part, in s: ProSlide) -> Int? { s.elements.firstIndex { $0.isTextBox && $0.name == p.box } }

    /// What decides how many words fit the box of the verse. Nil: the letters get as small as they have to.
    struct Room: Equatable { var width, height, size, least, kern: Double, margins: ProInsets, font: String, lines: NSParagraphStyle, capitals: Int, breaks: Int }
    static func room(_ s: ProSlide?) -> Room? {
        guard let s, let i = index(.verse, in: s) else { return nil }
        let e = s.elements[i], f = TextFit(e), a = RichText.baseAttributes(e); guard let least = f.least else { return nil }
        let p = (a[.paragraphStyle] as? NSParagraphStyle ?? .default).mutableCopy() as! NSMutableParagraphStyle; p.alignment = .left
        return Room(width: e.frame.width, height: e.frame.height, size: f.size, least: least, kern: a[.kern] as? Double ?? 0, margins: e.margins, font: (a[.font] as? NSFont)?.fontName ?? "", lines: p.copy() as! NSParagraphStyle, capitals: a[.proCaps] as? Int ?? 0, breaks: e.lineTransform.rawValue)
    }

    // MARK: Words
    typealias Attributes = [NSAttributedString.Key: Any]
    static func setText(_ e: inout ProElement, _ s: String) { let a = RichText.baseAttributes(e); RichText.store(NSAttributedString(string: s, attributes: a), in: &e, emptyStyle: a) }
    static func change(_ e: inout ProElement, _ f: (inout Attributes) -> Void) {
        var a = RichText.baseAttributes(e); f(&a)
        RichText.store(NSAttributedString(string: RichText.plain(e), attributes: a), in: &e, emptyStyle: a)
    }
    struct Style: Equatable { var family: String, size: Double, bold: Bool, italic: Bool, color: ProColor, alignment: NSTextAlignment, capitals: Bool, lines: Double }
    static func style(_ e: ProElement) -> Style {
        let a = RichText.baseAttributes(e), f = a[.font] as? NSFont ?? .systemFont(ofSize: 64), t = NSFontManager.shared.traits(of: f), p = a[.paragraphStyle] as? NSParagraphStyle ?? .default
        return Style(family: f.familyName ?? f.fontName, size: f.pointSize, bold: t.contains(.boldFontMask), italic: t.contains(.italicFontMask), color: ProColor(a[.foregroundColor] as? NSColor ?? .white), alignment: p.alignment,
                     capitals: a[.proCaps] as? Int == ProElement.Capitalization.allCaps.rawValue, lines: p.lineHeightMultiple == 0 ? 1 : p.lineHeightMultiple)
    }
    static func setFont(_ e: inout ProElement, family: String? = nil, size: Double? = nil, bold: Bool? = nil, italic: Bool? = nil) {
        change(&e) { a in
            let old = a[.font] as? NSFont ?? .systemFont(ofSize: 64), m = NSFontManager.shared; var f = old
            if let family { a[.proMissingFont] = nil; f = m.font(withFamily: family, traits: m.traits(of: old).intersection([.boldFontMask, .italicFontMask]), weight: 5, size: old.pointSize) ?? m.font(withFamily: family, traits: [], weight: 5, size: old.pointSize) ?? old }
            if let bold { f = m.convert(f, toHaveTrait: bold ? .boldFontMask : .unboldFontMask) }
            if let italic { f = m.convert(f, toHaveTrait: italic ? .italicFontMask : .unitalicFontMask) }
            if let size, let g = NSFont(descriptor: f.fontDescriptor, size: size) { f = g }
            a[.font] = f
        }
    }
    static func setColor(_ e: inout ProElement, _ c: ProColor) { change(&e) { $0[.foregroundColor] = c.ns; $0[.proFill] = nil } }
    static func setCapitals(_ e: inout ProElement, _ on: Bool) { change(&e) { $0[.proCaps] = on ? ProElement.Capitalization.allCaps.rawValue : nil } }
    static func setParagraph(_ e: inout ProElement, _ f: (NSMutableParagraphStyle) -> Void) {
        change(&e) { a in let p = (a[.paragraphStyle] as? NSParagraphStyle)?.mutableCopy() as? NSMutableParagraphStyle ?? NSMutableParagraphStyle(); f(p); a[.paragraphStyle] = p }
    }
    static func setShadow(_ e: inout ProElement, _ on: Bool) { if on, e.textShadow.opacity == 0 || (e.textShadow.blur == 0 && e.textShadow.offset == 0) { e.textShadow = ProShadow() }; e.textShadowEnabled = on }
}
