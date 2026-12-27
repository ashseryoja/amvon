import AppKit
import Core
import Render
import ProFormat

/// Makes and edits the slides behind props.
@MainActor enum PropArt {
    enum Shape: Int, CaseIterable { case rectangle = 1, ellipse = 2, rounded = 11
        var title: String { switch self { case .rectangle: "Rectangle"; case .ellipse: "Ellipse"; case .rounded: "Rounded rectangle" } }
        var symbol: String { switch self { case .rectangle: "rectangle"; case .ellipse: "circle"; case .rounded: "rectangle.roundedtop" } }
    }
    static func canvas(_ c: AppContext) -> ProSize { c.workspace.screens.items.first { !$0.isStage }?.size ?? ProSize(1920, 1080) }
    static func slide(_ data: Data) -> ProSlide { (try? WireMessage(data: data)).map(ProSlide.init(raw:)) ?? ProSlide(size: ProSize(1920, 1080)) }

    static func text(_ s: String, on size: ProSize) -> ProSlide {
        let k = size.height / 1080
        var e = ProElement(name: "Text", frame: ProRect((size.width * 0.05).rounded(), (size.height * 0.8).rounded(), (size.width * 0.9).rounded(), (size.height * 0.12).rounded()), rtf: NSAttributedString(string: s, attributes: RichText.attributes(font: "Helvetica Neue", size: (64 * k).rounded(), color: .white)).rtfData)
        e.textScaling = .fontDown; e.textShadowEnabled = true
        sync(&e)
        return holding([e], size)
    }
    static func shape(_ kind: Shape, on size: ProSize) -> ProSlide {
        let side = (size.height * 0.3).rounded(), wide = (side * 1.6).rounded()
        var e = ProElement(name: kind.title, frame: ProRect(((size.width - wide) / 2).rounded(), ((size.height - side) / 2).rounded(), wide, side))
        setShape(&e, kind); e.fillEnabled = true; e.fillColor = ProColor(1, 1, 1, 0.9)
        return holding([e], size)
    }
    /// The picture keeps its proportions, at most a third of the screen, in the lower right corner where logos usually go.
    static func image(_ url: URL, on size: ProSize) -> ProSlide? {
        guard let img = ImageCache.shared.image(url) else { return nil }
        let e = picture(url, img, box: ProRect(0, 0, size.width / 3, size.height / 3), on: size)
        return holding([place(e, .bottomTrailing, on: size)], size)
    }
    private static func picture(_ url: URL, _ img: CGImage, box: ProRect, on size: ProSize) -> ProElement {
        let k = min(1, box.width / Double(img.width), box.height / Double(img.height)), w = (Double(img.width) * k).rounded(), h = (Double(img.height) * k).rounded()
        var e = ProElement(name: url.deletingPathExtension().lastPathComponent, frame: ProRect(box.x + (box.width - w) / 2, box.y + (box.height - h) / 2, w, h))
        e.fillEnabled = true; e.fillMedia = ProMedia(url: url, content: .image, size: ProSize(Double(img.width), Double(img.height)))
        return e
    }
    static func element(_ url: URL, on size: ProSize) -> ProElement? { image(url, on: size)?.elements.first }
    /// Everything on a slide except its background and notes.
    static func copy(_ s: ProSlide, withBackground: Bool) -> ProSlide {
        var out = s
        out.id = newProID(); out.notesRTF = nil
        out.raw.edit([1]) { if !withBackground { $0.set(4, bool: false) } }
        return out
    }
    private static func holding(_ e: [ProElement], _ size: ProSize) -> ProSlide { var s = ProSlide(size: size); s.elements = e; return s }

    // MARK: Shapes and places
    static func shapeKind(_ e: ProElement) -> Shape? { Shape(rawValue: e.raw.at(1, 8, 3)?.int(1) ?? 1) }
    static func setShape(_ e: inout ProElement, _ s: Shape) {
        e.raw.edit([1, 8, 3]) { m in
            m.set(1, int: s.rawValue); m.set(2, nil)
            if s == .rounded { m.edit([2]) { $0.set(1, double: 0.3) } }
        }
    }
    enum Spot: CaseIterable { case topLeading, top, topTrailing, leading, center, trailing, bottomLeading, bottom, bottomTrailing
        var x: Int { switch self { case .topLeading, .leading, .bottomLeading: 0; case .top, .center, .bottom: 1; default: 2 } }
        var y: Int { switch self { case .topLeading, .top, .topTrailing: 0; case .leading, .center, .trailing: 1; default: 2 } }
        var title: String { [["Top left", "Top", "Top right"], ["Left", "Centre", "Right"], ["Bottom left", "Bottom", "Bottom right"]][y][x] }
    }
    static func place(_ e: ProElement, _ s: Spot, on size: ProSize) -> ProElement {
        var e = e; let f = e.frame, m = (size.height * 0.05).rounded()
        func at(_ i: Int, _ length: Double, _ full: Double) -> Double { i == 0 ? min(m, max(0, full - length)) : i == 1 ? ((full - length) / 2).rounded() : max(full - length - m, 0) }
        e.frame = ProRect(at(s.x, f.width, size.width), at(s.y, f.height, size.height), f.width, f.height)
        return e
    }

    // MARK: Text
    static func attributes(_ e: ProElement) -> [NSAttributedString.Key: Any] {
        let s = RichText.parse(e.rtf)
        return s.length > 0 ? s.attributes(at: 0, effectiveRange: nil) : RichText.attributes(font: e.fontName ?? "Helvetica Neue", size: e.fontSize ?? 64, color: e.textColor ?? .white, alignment: e.alignment ?? .center)
    }
    /// New words in the look of the old ones.
    static func setText(_ e: inout ProElement, _ s: String) {
        guard RichText.parse(e.rtf).string != s else { return }
        let a = attributes(e)
        // Empty text has no attributes to read back, so the stored ones keep them.
        sync(&e); e.rtf = NSAttributedString(string: s, attributes: a).rtfData
    }
    static func setFont(_ e: inout ProElement, family: String? = nil, size: Double? = nil, bold: Bool? = nil) {
        restyle(&e) { a in
            let old = a[.font] as? NSFont ?? .systemFont(ofSize: 64), m = NSFontManager.shared
            var f = old
            if let family { f = m.font(withFamily: family, traits: m.traits(of: old).intersection([.boldFontMask, .italicFontMask]), weight: 5, size: old.pointSize) ?? m.font(withFamily: family, traits: [], weight: 5, size: old.pointSize) ?? old }
            if let bold { f = m.convert(f, toHaveTrait: bold ? .boldFontMask : .unboldFontMask) }
            if let size, let g = NSFont(descriptor: f.fontDescriptor, size: size) { f = g }
            a[.font] = f
        }
    }
    static func setColor(_ e: inout ProElement, _ c: ProColor) { restyle(&e) { $0[.foregroundColor] = c.ns } }
    static func setAlignment(_ e: inout ProElement, _ al: ProElement.Alignment) {
        restyle(&e) { a in
            let p = (a[.paragraphStyle] as? NSParagraphStyle)?.mutableCopy() as? NSMutableParagraphStyle ?? NSMutableParagraphStyle()
            p.alignment = al.ns; a[.paragraphStyle] = p
        }
    }
    private static func restyle(_ e: inout ProElement, _ change: (inout [NSAttributedString.Key: Any]) -> Void) {
        let s = NSMutableAttributedString(attributedString: RichText.parse(e.rtf))
        if s.length == 0 { var a = attributes(e); change(&a); store(&e, a); return }
        s.enumerateAttributes(in: s.fullRange) { old, r, _ in var a = old; change(&a); s.setAttributes(a, range: r) }
        e.rtf = s.rtfData
        sync(&e)
    }
    /// ProPresenter reads some attributes from fields beside the rich text, so both say the same.
    private static func sync(_ e: inout ProElement) { store(&e, attributes(e)) }
    private static func store(_ e: inout ProElement, _ a: [NSAttributedString.Key: Any]) {
        if let f = a[.font] as? NSFont { e.fontName = f.fontName; e.fontSize = f.pointSize }
        e.textColor = ProColor(a[.foregroundColor] as? NSColor ?? .white)
        if let p = a[.paragraphStyle] as? NSParagraphStyle { e.alignment = switch p.alignment { case .left: .left; case .right: .right; case .center: .center; case .justified: .justified; default: .natural } }
    }
    static func style(_ e: ProElement) -> (family: String, size: Double, bold: Bool, color: ProColor, alignment: ProElement.Alignment) {
        let a = attributes(e), f = a[.font] as? NSFont ?? .systemFont(ofSize: 64)
        let al: ProElement.Alignment = switch (a[.paragraphStyle] as? NSParagraphStyle)?.alignment ?? .center { case .left: .left; case .right: .right; case .justified: .justified; case .natural: .natural; default: .center }
        return (f.familyName ?? f.fontName, f.pointSize, NSFontManager.shared.traits(of: f).contains(.boldFontMask), ProColor(a[.foregroundColor] as? NSColor ?? .white), al)
    }

    // MARK: Live text
    enum Link: Hashable { case none, clock, timer(UUID), other }
    static func link(_ e: ProElement, timers: [TimerSpec]) -> Link {
        guard let l = e.raw.messages(6).first(where: { $0.fields.first?.number != 9 }) else { return .none }
        if l.has(4) { return .clock }
        if let t = l.message(3) {
            let id = t.message(1)?.string(1) ?? "", name = t.string(2)
            return timers.first { $0.id.uuidString.caseInsensitiveCompare(id) == .orderedSame || $0.name == name }.map { .timer($0.id) } ?? .other
        }
        return .other
    }
    static func setLink(_ e: inout ProElement, _ l: Link, timers: [TimerSpec]) {
        var m = WireMessage()
        switch l {
        case .none: e.raw.set(6, messages: e.raw.messages(6).filter { $0.fields.first?.number == 9 }); return
        case .clock: m.set(4, message: WireMessage())
        case .timer(let id): m.edit([3]) { t in t.edit([1]) { $0.set(1, string: id.uuidString) }; t.set(2, string: timers.first { $0.id == id }?.name) }
        case .other: return
        }
        e.raw.set(6, messages: [m] + e.raw.messages(6).filter { $0.fields.first?.number == 9 })
    }
    static func showsClock(_ data: Data) -> Bool { slide(data).elements.contains { e in e.raw.messages(6).contains { $0.has(4) } } }
}
