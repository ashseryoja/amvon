import AppKit
import Core
import ProFormat
import Render

/// Reads `.pptx` directly: text, pictures, positions, notes and hidden slides. Animations, charts and SmartArt have no counterpart and are counted.
public struct PowerPoint {
    public enum Mode: String, CaseIterable, Sendable, Codable {
        case layout, text
        public var title: String { switch self { case .layout: "Keep the layout"; case .text: "Text only" } }
        public var help: String { switch self { case .layout: "Texts and pictures stay where they are on the slide."; case .text: "The words go into one text box per slide, in the style you choose." } }
    }
    public struct Result { public var presentation: ProPresentation; public var notes: [String] }

    private let zip: ZipReader, name: String
    private var xml: [String: XMLNode] = [:], links: [String: [String: (type: String, target: String)]] = [:], unsupported: [String: Int] = [:]
    private var scale = 1.0, canvas = ProSize(1920, 1080)
    private var written: [String: URL] = [:]
    private static let emu = 12_700.0

    public static func read(_ url: URL, mode: Mode, builder: DeckBuilder, mediaFolder: URL, progress: (Progress) -> Void = { _ in }) throws -> Result {
        let name = url.lastPathComponent, title = url.deletingPathExtension().lastPathComponent
        let zip: ZipReader
        do { zip = try ZipReader(url: url) } catch ArchiveError.notAnArchive {
            // Password-protected and pre-2007 files are OLE containers.
            let head = (try? FileHandle(forReadingFrom: url).read(upToCount: 8)) ?? Data()
            throw head.starts(with: [0xD0, 0xCF, 0x11, 0xE0]) ? ImportError.locked(name) : ImportError.unreadable(name)
        }
        try zip.checkPaths()
        var r = PowerPoint(zip: zip, name: name)
        return try Staged.write(to: mediaFolder, named: FileName.safe(title)) { folder, final in try r.build(title, mode, builder, folder, final, progress) }
    }
    private init(zip: ZipReader, name: String) { self.zip = zip; self.name = name }

    // MARK: Parts
    private mutating func part(_ path: String) -> XMLNode? {
        if let n = xml[path] { return n }
        guard let d = try? zip.data(path), let n = try? XMLNode.parse(d) else { return nil }
        xml[path] = n
        return n
    }
    private mutating func relations(_ path: String) -> [String: (type: String, target: String)] {
        if let r = links[path] { return r }
        let folder = (path as NSString).deletingLastPathComponent, file = (path as NSString).lastPathComponent
        var out: [String: (String, String)] = [:]
        for r in part("\(folder)/_rels/\(file).rels")?.all("Relationship") ?? [] where r["TargetMode"] != "External" {
            guard let id = r["Id"], let t = r["Target"] else { continue }
            var parts = t.hasPrefix("/") ? [] : folder.components(separatedBy: "/")
            for p in t.components(separatedBy: "/") where !p.isEmpty && p != "." { if p == ".." { if !parts.isEmpty { parts.removeLast() } } else { parts.append(p) } }
            out[id] = ((r["Type"] ?? "").components(separatedBy: "/").last ?? "", parts.joined(separator: "/"))
        }
        links[path] = out
        return out
    }
    private mutating func related(_ path: String, _ type: String) -> String? { relations(path).values.first { $0.type == type }?.target }

    // MARK: Building
    private mutating func build(_ title: String, _ mode: Mode, _ builder: DeckBuilder, _ folder: URL, _ final: URL, _ progress: (Progress) -> Void) throws -> Result {
        let main = "ppt/presentation.xml"
        guard let root = part(main) else { throw ImportError.unreadable(name) }
        let rel = relations(main), slides = (root.first("sldIdLst")?.all("sldId") ?? []).compactMap { $0["r:id"].flatMap { rel[$0]?.target } }
        guard !slides.isEmpty else { throw ImportError.empty(name) }
        guard slides.count <= 2000 else { throw ImportError.tooLarge(name) }
        let w = max(Double(root.first("sldSz")?["cx"] ?? "") ?? 12_192_000, 1), h = max(Double(root.first("sldSz")?["cy"] ?? "") ?? 6_858_000, 1)
        var b = builder
        if mode == .layout { b.size = ProSize(1920, (1920 * h / w).rounded()); b.theme = nil }
        canvas = b.size; scale = b.size.width / w
        var cues: [ProCue] = [], broken = 0
        for (i, path) in slides.enumerated() {
            progress(Progress("Reading slides", i, slides.count))
            guard let s = part(path) else { broken += 1; continue }
            let c = Context(slide: path, layout: related(path, "slideLayout"), master: nil, theme: nil)
            var cue = try mode == .layout ? layoutCue(s, resolve(c), b, folder, final) : textCue(s, resolve(c), b)
            if s["show"] == "0" { cue.isEnabled = false }
            if let n = related(path, "notesSlide").flatMap({ part($0) }) {
                let t = shapes(n.at("cSld", "spTree")).filter { $0.at("nvSpPr", "nvPr", "ph")?["type"] == "body" }.map { paragraphs($0).map(\.plain).joined(separator: "\n") }.joined(separator: "\n").trimmingCharacters(in: .whitespacesAndNewlines)
                if !t.isEmpty { cue.slide?.notesRTF = NSAttributedString(string: t, attributes: [.font: NSFont.systemFont(ofSize: 24)]).rtfData }
            }
            cues.append(cue)
        }
        guard !cues.isEmpty else { throw ImportError.unreadable(name) }
        var notes = unsupported.sorted { $0.key < $1.key }.map { "\($0.value.formatted()) × \($0.key) could not be carried over." }
        if broken > 0 { notes.append("\(plural(broken, "slide")) could not be read.") }
        return Result(presentation: b.presentation(title, sections: [("Slides", cues)]), notes: notes)
    }
    private struct Context { var slide: String, layout: String?, master: String?, theme: String? }
    private mutating func resolve(_ c: Context) -> Context {
        var c = c
        c.master = c.layout.flatMap { related($0, "slideMaster") }; c.theme = c.master.flatMap { related($0, "theme") }
        for p in [c.master, c.theme] { if let p { _ = part(p) } } // colours are looked up in both
        return c
    }
    private mutating func textCue(_ s: XMLNode, _ c: Context, _ b: DeckBuilder) -> ProCue {
        var lines: [String] = []
        for sp in shapes(s.at("cSld", "spTree")) where !["dt", "ftr", "sldNum"].contains(sp.at("nvSpPr", "nvPr", "ph")?["type"] ?? "") {
            let t = paragraphs(sp).map(\.plain).joined(separator: "\n").trimmingCharacters(in: .whitespacesAndNewlines)
            if !t.isEmpty { lines.append(t) }
        }
        let t = lines.joined(separator: "\n")
        return b.cue(t.isEmpty ? [] : b.boxes([(name: "Original", text: t)]))
    }
    private mutating func layoutCue(_ s: XMLNode, _ c: Context, _ b: DeckBuilder, _ folder: URL, _ final: URL) throws -> ProCue {
        var elements: [ProElement] = [], fill = ProColor.white
        // Background: the slide's own, otherwise the layout's, otherwise the master's.
        for path in [c.slide, c.layout, c.master].compactMap({ $0 }) {
            guard let bg = part(path)?.at("cSld", "bg") else { continue }
            if let p = bg.first("bgPr") {
                if let blip = p.at("blipFill", "blip")?["r:embed"], let e = try picture(blip, path, in: ProRect(0, 0, canvas.width, canvas.height), fills: true, name: "Background", b, folder, final) { elements.append(e) }
                else if let x = color(p.first("solidFill"), c) { fill = x }
                else if let g = p.at("gradFill", "gsLst")?.all("gs").first, let x = color(g, c) { fill = x }
            } else if let r = bg.first("bgRef"), let x = color(r, c) { fill = x }
            break
        }
        // Decoration of the master and layout, without their placeholders.
        for path in [c.master, c.layout].compactMap({ $0 }) where s["showMasterSp"] != "0" {
            if path == c.master, let l = c.layout, part(l)?["showMasterSp"] == "0" { continue }
            elements += try walk(part(path)?.at("cSld", "spTree"), path, c, .identity, decorationOnly: true, b, folder, final)
        }
        elements += try walk(s.at("cSld", "spTree"), c.slide, c, .identity, decorationOnly: false, b, folder, final)
        return b.cue(elements: elements, background: fill, themed: false)
    }
    /// Shapes of a tree in drawing order, opening groups.
    private func shapes(_ tree: XMLNode?) -> [XMLNode] { tree?.children.flatMap { $0.name == "sp" ? [$0] : $0.name == "grpSp" ? shapes($0) : $0.name == "AlternateContent" ? shapes($0.first("Fallback")) : [] } ?? [] }

    private struct Transform { var sx = 1.0, sy = 1.0, dx = 0.0, dy = 0.0; static let identity = Transform()
        func rect(_ r: ProRect) -> ProRect { ProRect(r.x * sx + dx, r.y * sy + dy, r.width * sx, r.height * sy) } }
    private static func rect(_ x: XMLNode?, _ o: String = "off", _ e: String = "ext") -> ProRect? {
        guard let x, let a = x.first(o), let b = x.first(e), let px = Double(a["x"] ?? ""), let py = Double(a["y"] ?? ""), let w = Double(b["cx"] ?? ""), let h = Double(b["cy"] ?? "") else { return nil }
        return ProRect(px, py, w, h)
    }
    private func place(_ r: ProRect) -> ProRect { ProRect(r.x * scale, r.y * scale, r.width * scale, r.height * scale) }

    private mutating func walk(_ tree: XMLNode?, _ path: String, _ c: Context, _ t: Transform, decorationOnly: Bool, _ b: DeckBuilder, _ folder: URL, _ final: URL) throws -> [ProElement] {
        var out: [ProElement] = []
        for n in tree?.children ?? [] {
            switch n.name {
            case "sp", "cxnSp":
                let ph = n.at("nvSpPr", "nvPr", "ph")
                if ph != nil, decorationOnly || ["dt", "ftr", "sldNum"].contains(ph?["type"] ?? "") { continue }
                guard let r = Self.rect(n.at("spPr", "xfrm")) ?? inherited(ph, c) else { continue }
                if let e = shape(n, frame: place(t.rect(r)), ph, c, b) { out.append(e) }
            case "pic":
                guard let r = Self.rect(n.at("spPr", "xfrm")) ?? inherited(n.at("nvPicPr", "nvPr", "ph"), c), let id = n.at("blipFill", "blip")?["r:embed"] else { continue }
                let name = n.at("nvPicPr", "cNvPr")?["name"] ?? "Picture"
                if var e = try picture(id, path, in: place(t.rect(r)), fills: false, name: name, b, folder, final) { e.rotation = rotation(n); out.append(e) }
                if n.at("nvPicPr", "nvPr", "videoFile") != nil { unsupported["embedded video", default: 0] += 1 }
            case "grpSp":
                let x = n.at("grpSpPr", "xfrm")
                var inner = t
                if let r = Self.rect(x), let child = Self.rect(x, "chOff", "chExt"), child.width > 0, child.height > 0 {
                    let sx = r.width / child.width, sy = r.height / child.height
                    inner = Transform(sx: t.sx * sx, sy: t.sy * sy, dx: t.dx + (r.x - child.x * sx) * t.sx, dy: t.dy + (r.y - child.y * sy) * t.sy)
                }
                out += try walk(n, path, c, inner, decorationOnly: decorationOnly, b, folder, final)
            case "graphicFrame":
                guard let r = Self.rect(n.first("xfrm")) else { continue }
                if let table = n.at("graphic", "graphicData", "tbl") {
                    let text = table.all("tr").map { row in row.all("tc").map { paragraphs($0).map(\.plain).joined(separator: " ") }.joined(separator: "\t") }.joined(separator: "\n")
                    if !text.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty { out.append(plainBox("Table", text, place(t.rect(r)), color(nil, c), b)); unsupported["table grid (its text was kept)", default: 0] += 1 }
                } else { unsupported[(n.at("graphic", "graphicData")?["uri"] ?? "").hasSuffix("chart") ? "chart" : "SmartArt or embedded object", default: 0] += 1 }
            case "AlternateContent": out += try walk(n.first("Fallback"), path, c, t, decorationOnly: decorationOnly, b, folder, final)
            default: break
            }
        }
        return out
    }
    private func rotation(_ n: XMLNode) -> Double { (Double(n.at("spPr", "xfrm")?["rot"] ?? "") ?? 0) / 60_000 }

    /// The placeholder a slide's box refers to, in the layout or master.
    private mutating func placeholder(_ ph: XMLNode?, _ path: String?) -> XMLNode? {
        guard let ph, let path, let tree = part(path)?.at("cSld", "spTree") else { return nil }
        let type = ph["type"] ?? "body", index = ph["idx"], all = shapes(tree)
        func kind(_ n: XMLNode) -> String { let t = n.at("nvSpPr", "nvPr", "ph")?["type"] ?? "body"; return t == "ctrTitle" ? "title" : t == "subTitle" || t == "obj" ? "body" : t }
        if let index, let m = all.first(where: { $0.at("nvSpPr", "nvPr", "ph")?["idx"] == index }) { return m }
        let want = type == "ctrTitle" ? "title" : type == "subTitle" || type == "obj" ? "body" : type
        return all.first { $0.at("nvSpPr", "nvPr", "ph") != nil && kind($0) == want }
    }
    private mutating func inherited(_ ph: XMLNode?, _ c: Context) -> ProRect? {
        for p in [c.layout, c.master] { if let r = Self.rect(placeholder(ph, p)?.at("spPr", "xfrm")) { return r } }
        return nil
    }

    private mutating func shape(_ n: XMLNode, frame: ProRect, _ ph: XMLNode?, _ c: Context, _ b: DeckBuilder) -> ProElement? {
        let pr = n.first("spPr"), name = n.at("nvSpPr", "cNvPr")?["name"] ?? ""
        let layers = [n, placeholder(ph, c.layout), placeholder(ph, c.master)].compactMap { $0 }
        let paras = paragraphs(n), hasText = paras.contains { !$0.plain.isEmpty }
        var fill = color(pr?.first("solidFill"), c)
        if fill == nil, pr?.first("noFill") == nil, let g = pr?.at("gradFill", "gsLst")?.all("gs").first { fill = color(g, c) }
        if fill == nil, pr?.first("noFill") == nil, pr?.first("gradFill") == nil, let r = n.at("style", "fillRef"), r["idx"] != "0" { fill = color(r, c) }
        let line = pr?.first("ln"), stroke = line?.first("noFill") == nil ? color(line?.first("solidFill"), c) : nil
        guard hasText || fill != nil || stroke != nil, frame.width > 0 || frame.height > 0 else { return nil }
        var e: ProElement
        if hasText {
            let text = attributed(paras, layers, ph, c)
            e = ProElement(name: name, frame: frame, rtf: text.rtfData ?? Data())
            let a = text.attributes(at: 0, effectiveRange: nil), f = a[.font] as? NSFont
            e.fontName = f?.fontName; e.fontSize = f.map { Double($0.pointSize) }; e.textColor = (a[.foregroundColor] as? NSColor).map(ProColor.init)
            switch layers.compactMap({ $0.at("txBody", "bodyPr")?["anchor"] }).first { case "ctr": e.verticalAlignment = .middle; case "b": e.verticalAlignment = .bottom; default: e.verticalAlignment = .top }
            e.textScaling = .fontDown // fonts differ between programs, and cut-off text is worse than smaller text
        } else { e = ProElement(name: name, frame: frame) }
        e.fillEnabled = fill != nil; if let fill { e.fillColor = fill }
        if let stroke { e.strokeEnabled = true; e.strokeColor = stroke; e.strokeWidth = max(1, (Double(line?["w"] ?? "") ?? 9525) * scale) }
        e.rotation = rotation(n)
        switch pr?.first("prstGeom")?["prst"] {
        case "ellipse": e.raw.edit([1, 8, 3]) { $0.set(1, int: 2) }
        case "roundRect": e.raw.edit([1, 8, 3]) { $0.set(1, int: 11); $0.edit([2]) { $0.set(1, double: 0.33) } }
        default: break
        }
        return e
    }
    private func plainBox(_ name: String, _ text: String, _ frame: ProRect, _ c: ProColor?, _ b: DeckBuilder) -> ProElement {
        var box = b; box.font = "Helvetica Neue"
        var e = box.element(.init(name, text, frame: frame, fontSize: 36, alignment: .left, vertical: .top))
        if let c { e.rtf = NSAttributedString(string: text, attributes: RichText.attributes(font: "Helvetica Neue", size: 36, color: c, alignment: .left)).rtfData; e.textColor = c }
        return e
    }
    private mutating func picture(_ id: String, _ path: String, in area: ProRect, fills: Bool, name: String, _ b: DeckBuilder, _ folder: URL, _ final: URL) throws -> ProElement? {
        guard let target = relations(path)[id]?.target, let entry = zip.entry(target) else { unsupported["linked picture", default: 0] += 1; return nil }
        let file = FileName.safe((target as NSString).lastPathComponent)
        guard PictureImport.extensions.contains((file as NSString).pathExtension.lowercased()) else { unsupported["picture in the format \((file as NSString).pathExtension.uppercased())", default: 0] += 1; return nil }
        let local = folder.appendingPathComponent(file)
        if written[target] == nil { try zip.extract(entry, to: local); written[target] = final.appendingPathComponent(file) }
        guard let size = MediaSearch.pictureSize(local) else { unsupported["damaged picture", default: 0] += 1; return nil }
        var e = b.picture(written[target]!, pixels: size, name: name, fills: fills, in: area)
        if !fills { e.frame = area }
        return e
    }

    // MARK: Text
    private struct Paragraph { var props: XMLNode?; var level: Int; var runs: [(text: String, props: XMLNode?)]; var plain: String { runs.map(\.text).joined() } }
    private func paragraphs(_ n: XMLNode) -> [Paragraph] {
        (n.first("txBody")?.all("p") ?? []).map { p in
            Paragraph(props: p.first("pPr"), level: min(max(Int(p.first("pPr")?["lvl"] ?? "") ?? 0, 0), 8), runs: p.children.compactMap { r in
                switch r.name { case "r", "fld": (r.first("t")?.text ?? "", r.first("rPr")); case "br": ("\u{2028}", r.first("rPr")); default: nil }
            })
        }
    }
    private mutating func attributed(_ paras: [Paragraph], _ layers: [XMLNode], _ ph: XMLNode?, _ c: Context) -> NSAttributedString {
        let type = ph?["type"] ?? (ph == nil ? "" : "body")
        let styles = c.master.flatMap { part($0) }?.first("txStyles")?.first(type == "title" || type == "ctrTitle" ? "titleStyle" : ph == nil ? "otherStyle" : "bodyStyle")
        let shrink = (Double(layers.first?.at("txBody", "bodyPr", "normAutofit")?["fontScale"] ?? "") ?? 100_000) / 100_000
        let shapeColor = color(layers.first?.at("style", "fontRef"), c)
        let out = NSMutableAttributedString()
        for (i, p) in paras.enumerated() {
            let key = "lvl\(p.level + 1)pPr"
            // Nearest first: paragraph, the shape's list style, layout, master, master text styles.
            let chain = [p.props] + layers.map { $0.at("txBody", "lstStyle", key) } + [styles?.first(key)]
            let style = NSMutableParagraphStyle()
            switch chain.compactMap({ $0?["algn"] }).first { case "ctr": style.alignment = .center; case "r": style.alignment = .right; case "just": style.alignment = .justified; default: style.alignment = .left }
            let base = chain.map { $0?.first("defRPr") }
            func attributes(_ r: XMLNode?) -> [NSAttributedString.Key: Any] {
                let all = ([r] + base).compactMap { $0 }
                let points = (all.compactMap { Double($0["sz"] ?? "") }.first ?? 1800) / 100 * shrink
                let bold = all.compactMap { $0["b"] }.first.map { $0 == "1" || $0 == "true" } ?? false, italic = all.compactMap { $0["i"] }.first.map { $0 == "1" || $0 == "true" } ?? false
                var family = all.compactMap { $0.first("latin")?["typeface"] }.first ?? "+mn-lt"
                if family.hasPrefix("+") { family = c.theme.flatMap { xml[$0] }?.at("themeElements", "fontScheme", family.hasPrefix("+mj") ? "majorFont" : "minorFont", "latin")?["typeface"] ?? "Helvetica Neue" }
                let size = max(4, points * Self.emu * scale)
                let traits: NSFontTraitMask = [bold ? .boldFontMask : [], italic ? .italicFontMask : []]
                let font = NSFontManager.shared.font(withFamily: family, traits: traits, weight: bold ? 9 : 5, size: size) ?? NSFontManager.shared.font(withFamily: "Helvetica Neue", traits: traits, weight: bold ? 9 : 5, size: size) ?? .systemFont(ofSize: size)
                let ink = all.compactMap { color($0.first("solidFill"), c) }.first
                let own = r.flatMap { color($0.first("solidFill"), c) }
                var a: [NSAttributedString.Key: Any] = [.font: font, .foregroundColor: (own ?? shapeColor ?? ink ?? color(named: "tx1", c) ?? .black).ns, .paragraphStyle: style]
                if let u = r?["u"], u != "none" { a[.underlineStyle] = 1 }
                return a
            }
            let bullets = chain.compactMap { $0 }.first { $0.first("buNone") != nil || $0.first("buChar") != nil || $0.first("buAutoNum") != nil }
            if !p.plain.trimmingCharacters(in: .whitespaces).isEmpty, let bullets, bullets.first("buNone") == nil {
                let mark = bullets.first("buChar")?["char"].flatMap { $0.unicodeScalars.first.map { $0.value >= 0xF000 } == true ? "•" : $0 } ?? "\(paras[...i].filter { $0.level == p.level && !$0.plain.isEmpty }.count)."
                out.append(NSAttributedString(string: "\(mark) ", attributes: attributes(p.runs.first?.props)))
            }
            for r in p.runs { out.append(NSAttributedString(string: r.text, attributes: attributes(r.props))) }
            if i < paras.count - 1 { out.append(NSAttributedString(string: "\n", attributes: attributes(p.runs.last?.props))) }
        }
        return out
    }

    // MARK: Colour
    private func color(_ n: XMLNode?, _ c: Context) -> ProColor? {
        guard let n else { return nil }
        for x in n.children {
            var k: ProColor?
            switch x.name {
            case "srgbClr": k = Self.hex(x["val"])
            case "sysClr": k = Self.hex(x["lastClr"]) ?? (x["val"] == "windowText" ? .black : .white)
            case "schemeClr": k = color(named: x["val"] ?? "", c)
            case "prstClr": k = ["black": ProColor.black, "white": .white, "red": ProColor(1, 0, 0), "blue": ProColor(0, 0, 1), "green": ProColor(0, 0.5, 0), "yellow": ProColor(1, 1, 0)][x["val"] ?? ""]
            default: continue
            }
            guard var k else { continue }
            func amount(_ name: String) -> Double? { Double(x.first(name)?["val"] ?? "").map { $0 / 100_000 } }
            // Luminance changes; close enough to PowerPoint for flat colours.
            if let m = amount("lumMod") { k = ProColor(k.r * m, k.g * m, k.b * m, k.a) }
            if let o = amount("lumOff") { k = ProColor(min(1, k.r + o), min(1, k.g + o), min(1, k.b + o), k.a) }
            if let s = amount("shade") { k = ProColor(k.r * s, k.g * s, k.b * s, k.a) }
            if let t = amount("tint") { k = ProColor(1 - (1 - k.r) * t, 1 - (1 - k.g) * t, 1 - (1 - k.b) * t, k.a) }
            if let a = amount("alpha") { k.a = a }
            return k
        }
        return nil
    }
    private func color(named name: String, _ c: Context) -> ProColor? {
        let map = c.master.flatMap { xml[$0] }?.first("clrMap")
        let key = map?[name] ?? ["tx1": "dk1", "tx2": "dk2", "bg1": "lt1", "bg2": "lt2"][name] ?? name
        guard let n = c.theme.flatMap({ xml[$0] })?.at("themeElements", "clrScheme", key) else { return key == "lt1" ? .white : key == "dk1" ? .black : nil }
        return Self.hex(n.first("srgbClr")?["val"]) ?? Self.hex(n.first("sysClr")?["lastClr"])
    }
    private static func hex(_ s: String?) -> ProColor? {
        guard let s, s.count == 6, let v = Int(s, radix: 16) else { return nil }
        return ProColor(Double(v >> 16 & 255) / 255, Double(v >> 8 & 255) / 255, Double(v & 255) / 255)
    }
}
