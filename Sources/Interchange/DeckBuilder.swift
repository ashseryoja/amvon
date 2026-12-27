import AppKit
import Core
import ProFormat
import Render

/// Turns text and pictures into presentations. Everything imported goes through here, so all of it opens in any program that reads `.pro`.
public struct DeckBuilder: Sendable {
    public var size = ProSize(1920, 1080), theme: ProSlide?, groups: [NamedColor] = []
    public var font = "Helvetica Neue Bold", fontSize = 90.0
    /// Long words get smaller until they fit the style.
    public var fits = false
    /// A look for Bible verses. It takes the place of the style.
    public var look: ProSlide? { didSet { if let look { size = look.size } } }
    public init(theme: ProSlide? = nil, groups: [NamedColor] = []) { self.theme = theme; self.groups = groups; if let theme { size = theme.size } }

    public struct TextBox: Equatable, Sendable {
        public var name: String, text: String, frame: ProRect, fontSize: Double, alignment = ProElement.Alignment.center, vertical = ProElement.VerticalAlignment.middle
        public init(_ name: String, _ text: String, frame: ProRect, fontSize: Double, alignment: ProElement.Alignment = .center, vertical: ProElement.VerticalAlignment = .middle) {
            (self.name, self.text, self.frame, self.fontSize, self.alignment, self.vertical) = (name, text, frame, fontSize, alignment, vertical)
        }
    }
    /// Places for one, two or more texts, on a canvas of 1920 × 1080 stretched to the slide size.
    public func boxes(_ texts: [(name: String, text: String)]) -> [TextBox] {
        let kx = size.width / 1920, ky = size.height / 1080, n = Double(max(texts.count, 1)), h = (900 - 40 * (n - 1)) / n
        return texts.enumerated().map { i, t in TextBox(t.name, t.text, frame: ProRect(120 * kx, (90 + Double(i) * (h + 40)) * ky, 1680 * kx, h * ky), fontSize: fontSize * ky / (n > 1 ? 1.25 : 1)) }
    }
    public func element(_ b: TextBox) -> ProElement {
        let rtf = NSAttributedString(string: b.text, attributes: RichText.attributes(font: font, size: b.fontSize, color: .white, alignment: b.alignment)).rtfData
        var e = ProElement(name: b.name, frame: b.frame, rtf: rtf ?? Data())
        e.fontName = NSFont(name: font, size: 12)?.fontName ?? "HelveticaNeue-Bold"; e.fontSize = b.fontSize; e.textColor = .white; e.alignment = b.alignment
        e.verticalAlignment = b.vertical; e.textScaling = .fontDown
        return e
    }
    public func cue(_ boxes: [TextBox], name: String = "") -> ProCue { cue(elements: boxes.map(element), name: name) }
    /// A slide with these elements, in the look of the theme slide if there is one.
    public func cue(elements: [ProElement], background: ProColor? = nil, name: String = "", themed: Bool = true) -> ProCue {
        var c = ProCue.blank(size: size), s = c.slide!
        let id = s.id
        s.elements = elements
        if let background { s.background = background; s.drawsBackground = true }
        if themed, let theme = look ?? theme {
            s = look != nil ? Theming.scripture(theme, to: s) : fits ? Theming.fit(theme, to: s) : Theming.apply(theme, to: s); s.id = id
            if theme.drawsBackground { s.background = theme.background; s.drawsBackground = true }
            let own = Set(elements.map(\.id))
            s.elements = s.elements.map { e in var e = e; if !own.contains(e.id) { e.id = newProID() }; return e } // theme shapes repeat on every slide
        }
        c.slide = s
        if !name.isEmpty { c.name = name }
        return c
    }
    public func picture(_ url: URL, pixels: ProSize, name: String = "Picture", fills: Bool = false, in area: ProRect? = nil) -> ProElement {
        let a = area ?? ProRect(0, 0, size.width, size.height)
        let k = (fills ? max : min)(a.width / max(pixels.width, 1), a.height / max(pixels.height, 1)), w = pixels.width * k, h = pixels.height * k
        var e = ProElement(name: name, frame: ProRect(a.x + (a.width - w) / 2, a.y + (a.height - h) / 2, w, h))
        e.fillEnabled = true; e.fillMedia = ProMedia(url: url, content: .image, size: pixels)
        return e
    }

    /// The workspace's own spelling and colour of a group. “Verse 7” borrows the colour of “Verse” or “Verse 1”.
    public func group(_ name: String, cues: [ProCue]) -> ProGroup {
        func find(_ n: String) -> NamedColor? { groups.first { $0.name.caseInsensitiveCompare(n) == .orderedSame } }
        let base = name.replacingOccurrences(of: " \\d+$", with: "", options: .regularExpression)
        let known = find(name)
        var g = ProGroup(name: known?.name ?? name, color: (known ?? find(base) ?? find(base + " 1"))?.color ?? ProColor(0.35, 0.38, 0.43))
        if let k = known?.key?.uppercased().unicodeScalars.first?.value, (65...90).contains(k) { g.hotKey = Int(k) - 64 }
        g.cueIDs = cues.map(\.id)
        return g
    }
    public func presentation(_ name: String, sections: [(name: String, cues: [ProCue])], order: [Int]? = nil) -> ProPresentation {
        var p = ProPresentation(name: name, size: size)
        p.groups = sections.map { group($0.name, cues: $0.cues) }
        p.cues = sections.flatMap(\.cues)
        if let order {
            let a = ProArrangement(name: "Song order", groupIDs: order.compactMap { p.groups.indices.contains($0) ? p.groups[$0].id : nil })
            p.arrangements = [a]; p.selectedArrangementID = a.id
        }
        return p
    }
    public func presentation(_ name: String, deck: LyricDeck) -> ProPresentation {
        presentation(name, sections: deck.sections.map { s in (s.name, s.slides.map { t in cue(boxes(zip(deck.boxes, t).map { ($0, $1) })) }) }, order: deck.order)
    }
}

/// File names that are safe on every system, and never replace something that is already there.
public enum FileName {
    public static func safe(_ s: String, fallback: String = "Untitled") -> String {
        var t = s.components(separatedBy: CharacterSet(charactersIn: "/\\:*?\"<>|").union(.controlCharacters).union(.newlines)).joined(separator: "-").trimmingCharacters(in: .whitespaces)
        while t.hasPrefix(".") { t.removeFirst() }
        while t.utf8.count > 180 { t.removeLast() }
        return t.isEmpty ? fallback : t
    }
    public static func free(_ folder: URL, _ name: String, _ ext: String) -> URL {
        func url(_ n: String) -> URL { ext.isEmpty ? folder.appendingPathComponent(n) : folder.appendingPathComponent("\(n).\(ext)") }
        var u = url(name), n = 2
        while FileManager.default.fileExists(atPath: u.path) { u = url("\(name) \(n)"); n += 1 }
        return u
    }
}
