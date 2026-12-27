import Foundation

public enum BibleError: LocalizedError, Equatable {
    case unknown(String), empty(String), tooLarge(String)
    public var errorDescription: String? {
        switch self {
        case .unknown(let n): "“\(n)” is not a Bible text Amvon can read. It opens USFM, OSIS and Zefania XML files, ProPresenter modules (bible.db3) and SoftProjector .spb files."
        case .empty(let n): "No verses were found in “\(n)”."
        case .tooLarge(let n): "“\(n)” is too large for a Bible text."
        }
    }
}

/// Reads Bible files of several formats, told apart by their content.
public enum BibleFile {
    public static let extensions = ["usfm", "sfm", "xml", "osis", "spb", "db3", "zip", "txt"]
    static let limit = 200 << 20

    /// A file, an archive or a folder with one file per book.
    public static func read(_ url: URL, isCancelled: () -> Bool = { false }) throws -> Bible {
        let name = url.lastPathComponent
        var parts: [(String, Data)] = []
        if (try url.resourceValues(forKeys: [.isDirectoryKey])).isDirectory == true {
            if let m = try BibleModule.inside(url) { return finished(try BibleModule.read(m)) }
            let files = ((try? FileManager.default.contentsOfDirectory(at: url, includingPropertiesForKeys: [.fileSizeKey], options: .skipsHiddenFiles)) ?? []).sorted { $0.lastPathComponent.localizedStandardCompare($1.lastPathComponent) == .orderedAscending }
            var total = 0
            for f in files where extensions.contains(f.pathExtension.lowercased()) && f.pathExtension.lowercased() != "zip" {
                total += (try? f.resourceValues(forKeys: [.fileSizeKey]))?.fileSize ?? 0
                guard total <= limit else { throw BibleError.tooLarge(name) }
                parts.append((f.lastPathComponent, try Data(contentsOf: f)))
            }
        } else {
            guard (try url.resourceValues(forKeys: [.fileSizeKey])).fileSize ?? 0 <= limit else { throw BibleError.tooLarge(name) }
            if url.pathExtension.lowercased() == BibleModule.fileExtension { return finished(try BibleModule.read(url)) }
            let d = try Data(contentsOf: url)
            if d.starts(with: [0x50, 0x4b]) {
                var l = ZipReader.Limits(); l.total = Int64(limit); l.memoryEntry = Int64(limit); l.entries = 5000
                let zip = try ZipReader(data: d, limits: l)
                let modules = zip.entries.filter { !$0.isDirectory && !$0.isLink && !$0.name.hasPrefix("__MACOSX") && ($0.name as NSString).pathExtension.lowercased() == BibleModule.fileExtension }
                if modules.count > 1 { throw BibleModule.Failure.several(name) }
                if let m = modules.first {
                    let beside = (m.name as NSString).deletingLastPathComponent, meta = zip.entries.first { ($0.name as NSString).deletingLastPathComponent == beside && ($0.name as NSString).lastPathComponent.lowercased() == BibleModule.metadataName }
                    return finished(try BibleModule.read(try zip.data(m), metadata: try meta.map { try zip.data($0) }, name: url.deletingPathExtension().lastPathComponent))
                }
                for e in zip.entries.sorted(by: { $0.name.localizedStandardCompare($1.name) == .orderedAscending }) where !e.isDirectory && !e.isLink && !e.name.hasPrefix("__MACOSX") && extensions.contains((e.name as NSString).pathExtension.lowercased()) { parts.append((e.name, try zip.data(e))) }
            } else { parts = [(name, d)] }
        }
        var out = Bible(name: url.deletingPathExtension().lastPathComponent), usfm: [Bible.Book] = [], title: String?
        for (n, d) in parts {
            if isCancelled() { throw CancellationError() }
            guard let kind = kind(d) else { continue }
            switch kind {
            case .osis: out = merge(out, try OSISReader.read(d)); case .zefania: out = merge(out, try ZefaniaReader.read(d)); case .simple: out = merge(out, try SimpleReader.read(d))
            case .softProjector: guard let t = TextFile.decode(d) else { throw BibleError.unknown(n) }; out = merge(out, SoftProjectorReader.read(t))
            case .usfm: guard let t = TextFile.decode(d) else { throw BibleError.unknown(n) }; let r = USFMReader.read(t); usfm += r.books; title = title ?? r.title
            }
        }
        if !usfm.isEmpty { out = merge(out, Bible(name: title ?? "", books: usfm)) }
        guard !parts.isEmpty else { throw BibleError.unknown(name) }
        guard out.verseCount > 0 else { throw parts.contains { kind($0.1) != nil } ? BibleError.empty(name) : BibleError.unknown(name) }
        return finished(out)
    }
    enum Kind { case usfm, osis, zefania, simple, softProjector }
    static func kind(_ d: Data) -> Kind? {
        guard let head = TextFile.decode(d.prefix(64 << 10)) ?? String(data: d.prefix(64 << 10), encoding: .isoLatin1) else { return nil }
        if head.contains("##spDataVersion") { return .softProjector }
        if head.range(of: "<(\\w+:)?osis[\\s>]", options: .regularExpression) != nil { return .osis }
        if head.range(of: "<XMLBIBLE[\\s>]", options: [.regularExpression, .caseInsensitive]) != nil { return .zefania }
        if head.range(of: "<bible[\\s>]", options: [.regularExpression, .caseInsensitive]) != nil { return .simple }
        if head.range(of: "(^|\\n)\\s*\\\\(id|c|v|h|mt\\d?) ", options: .regularExpression) != nil { return .usfm }
        return nil
    }
    private static func merge(_ a: Bible, _ b: Bible) -> Bible {
        var a = a
        if !b.name.isEmpty { a.name = b.name }; if !b.abbreviation.isEmpty { a.abbreviation = b.abbreviation }; if !b.language.isEmpty { a.language = b.language }
        a.books += b.books
        return a
    }
    /// Joins parts of the same book, fills in names and guesses the language from the letters.
    static func finished(_ b: Bible) -> Bible {
        var out = b; out.books = []
        for x in b.books where x.chapters.contains(where: { !$0.isEmpty }) {
            if let i = out.books.firstIndex(where: { $0.code == x.code }) { for (c, v) in x.chapters.enumerated() where !v.isEmpty { while out.books[i].chapters.count <= c { out.books[i].chapters.append([]) }; if out.books[i].chapters[c].isEmpty { out.books[i].chapters[c] = v } } } else { out.books.append(x) }
        }
        if out.language.isEmpty, let t = out.books.first?.chapters.first(where: { !$0.isEmpty })?.first?.text {
            switch LyricParser.script(t) { case .armenian: out.language = "hy"; case .cyrillic: out.language = "ru"; default: break }
        }
        for i in out.books.indices where out.books[i].name.isEmpty { out.books[i].name = BibleBook.code(out.books[i].code)?.name(language: out.language) ?? out.books[i].code }
        return out
    }
}

/// Collects verses as they come, whatever their order.
struct BibleCollector {
    var books: [Bible.Book] = []
    private var index: [String: Int] = [:]
    mutating func name(_ code: String, _ name: String) { let i = place(code); if books[i].name.isEmpty { books[i].name = BibleCollector.clean(name) } }
    private mutating func place(_ code: String) -> Int { if let i = index[code] { return i }; books.append(.init(code: code, name: "", chapters: [])); index[code] = books.count - 1; return books.count - 1 }
    mutating func add(_ code: String, _ chapter: Int, _ verse: Int, end: Int? = nil, _ text: String) {
        let t = Self.clean(text)
        guard !t.isEmpty, (1...200).contains(chapter), (0...300).contains(verse) else { return }
        let i = place(code)
        while books[i].chapters.count < chapter { books[i].chapters.append([]) }
        if let j = books[i].chapters[chapter - 1].lastIndex(where: { $0.number == verse }) { books[i].chapters[chapter - 1][j].text += " " + t }
        else {
            let v = Bible.Verse(verse, t, end: end.flatMap { $0 > verse && $0 <= 300 ? $0 : nil })
            let at = books[i].chapters[chapter - 1].lastIndex { $0.number < verse }.map { $0 + 1 } ?? 0
            books[i].chapters[chapter - 1].insert(v, at: at)
        }
    }
    static func clean(_ s: String) -> String {
        s.replacingOccurrences(of: "\u{AD}", with: "").replacingOccurrences(of: "¶", with: " ").components(separatedBy: .whitespacesAndNewlines).filter { !$0.isEmpty }.joined(separator: " ").replacingOccurrences(of: " ([,.])(?= |$)", with: "$1", options: .regularExpression) // left behind where a note was
    }
}

enum USFMReader {
    /// Markers whose text up to the end of the line is not part of a verse.
    private static let headings: Set<String> = ["ide", "sts", "rem", "usfm", "toc", "toca", "mt", "mte", "ms", "mr", "s", "sr", "r", "d", "sp", "cl", "cp", "cd", "imt", "is", "ip", "ipi", "im", "imi", "ipq", "imq", "ipr", "iq", "ib", "ili", "iot", "io", "iex", "imte", "ie", "h", "id", "restore", "qa", "sd", "lit", "periph", "k"]
    /// Markers with an end marker whose content is left out.
    private static let notes: Set<String> = ["f", "fe", "ef", "x", "ex", "fig", "rq", "va", "vp", "ca", "pro", "xt", "jmp"]
    private static let paragraphs: Set<String> = ["p", "m", "q", "pi", "li", "nb", "b", "pc", "qc", "qr", "qm", "qd", "mi", "pm", "pmo", "pmc", "pmr", "po", "pr", "cls", "tr", "tc", "tcr", "th", "thr", "lh", "lf", "lim", "ph"]
    static func read(_ text: String) -> (title: String?, books: [Bible.Book]) {
        var c = BibleCollector(), code: String?, chapter = 0, verse: (Int, Int?)?, buffer = "", names: [String: String] = [:], title: String?
        func flush() { if let code, let v = verse, chapter > 0 { c.add(code, chapter, v.0, end: v.1, buffer) }; buffer = "" }
        let s = Array(text.replacingOccurrences(of: "\r\n", with: "\n").replacingOccurrences(of: "\r", with: "\n").replacingOccurrences(of: "~", with: " ").replacingOccurrences(of: "//", with: " ").unicodeScalars)
        var i = 0
        func line() -> String { var o = String.UnicodeScalarView(); while i < s.count, s[i] != "\n" { o.append(s[i]); i += 1 }; return String(o).trimmingCharacters(in: .whitespaces) }
        func word() -> String { while i < s.count, s[i] == " " { i += 1 }; var o = String.UnicodeScalarView(); while i < s.count, s[i] != " ", s[i] != "\n", s[i] != "\\" { o.append(s[i]); i += 1 }; return String(o) }
        while i < s.count {
            guard s[i] == "\\" else { buffer.unicodeScalars.append(s[i] == "\n" ? " " : s[i]); i += 1; continue }
            i += 1
            if i < s.count, s[i] == "+" { i += 1 }
            var m = ""
            while i < s.count, CharacterSet.alphanumerics.contains(s[i]) || s[i] == "-" { m.unicodeScalars.append(s[i]); i += 1 }
            let closes = i < s.count && s[i] == "*"
            if closes { i += 1; continue }
            let base = m.replacingOccurrences(of: "\\d+$", with: "", options: .regularExpression)
            if m.hasSuffix("-s") || m.hasSuffix("-e") || base == "z" || m.hasPrefix("z") { // milestones: \zaln-s |attributes\*
                while i < s.count, s[i] != "\\", s[i] != "\n" { i += 1 }
                if i + 1 < s.count, s[i] == "\\", s[i + 1] == "*" { i += 2 }
                continue
            }
            switch m {
            case "id": flush(); verse = nil; chapter = 0; let w = word().uppercased(); code = BibleBook.code(w)?.code ?? (w.isEmpty ? nil : w); title = title ?? name(line())
            case "c": flush(); verse = nil; chapter = Int(word().prefix { $0.isNumber }) ?? 0
            case "v":
                flush()
                let n = word().replacingOccurrences(of: "[–—,]", with: "-", options: .regularExpression).components(separatedBy: "-").map { Int($0.prefix { $0.isNumber }) }
                verse = (n.first ?? nil).map { ($0, n.count > 1 ? n.last! : nil) }
            case "h", "toc1", "toc2", "mt", "mt1": let l = line(); if let code, !l.isEmpty { names["\(code) \(m)"] = l }; if m == "toc2" || m == "h", let code { let n = names["\(code) h"] ?? names["\(code) toc2"]; if let n { c.name(code, n) } }
            default:
                if notes.contains(base) {
                    // Up to the matching end marker, or to the end of the paragraph if there is none.
                    let end = Array("\\\(m)*".unicodeScalars); var j = i, found = false
                    while j < s.count, j - i < 20_000 { if s[j] == "\\", j + end.count <= s.count, Array(s[j..<j + end.count]) == end { found = true; break }; if s[j] == "\\", j + 2 < s.count, s[j + 1] == "v" || s[j + 1] == "c", s[j + 2] == " " { break }; j += 1 }
                    if found { i = j + end.count } else { _ = line() }
                } else if headings.contains(base) { _ = line() }
                else if base == "w" || base == "rb" || base == "k" { // \w word|attributes\w*
                    while i < s.count, s[i] != "\\", s[i] != "|" { buffer.unicodeScalars.append(s[i] == "\n" ? " " : s[i]); i += 1 }
                    if i < s.count, s[i] == "|" { while i < s.count, s[i] != "\\" { i += 1 } }
                } else {
                    if paragraphs.contains(base) { buffer += " " }
                    if i < s.count, s[i] == " " { i += 1 } // the space after a marker belongs to the marker
                }
            }
        }
        flush()
        for b in c.books where b.name.isEmpty { if let n = names["\(b.code) h"] ?? names["\(b.code) toc2"] ?? names["\(b.code) toc1"] ?? names["\(b.code) mt1"] ?? names["\(b.code) mt"] { c.name(b.code, n) } }
        return (title, c.books)
    }
    /// “\\id GEN - Name of the translation”; file names and dates are not names.
    private static func name(_ rest: String) -> String? {
        let t = (rest.components(separatedBy: " - ").last ?? rest).trimmingCharacters(in: CharacterSet(charactersIn: " -–"))
        return t.count > 3 && t.count < 80 && t.range(of: "\\d|\\.u?sfm", options: [.regularExpression, .caseInsensitive]) == nil ? t : nil
    }
}

/// Shared by the XML formats: gathers text of the current verse and leaves out notes and headings.
class BibleXML: NSObject, XMLParserDelegate {
    var out = BibleCollector(), info: [String: String] = [:], text = "", skip = 0, capture: String?
    var ignored: Set<String> { [] }
    static func n(_ s: String?) -> Int? { s.flatMap { Int($0.trimmingCharacters(in: .whitespaces).prefix { $0.isNumber }) } }
    func parser(_ p: XMLParser, didStartElement e: String, namespaceURI: String?, qualifiedName: String?, attributes a: [String: String]) {
        let k = XMLStream.local(e).lowercased()
        if skip > 0 || ignored.contains(k) { skip += 1; return }
        start(k, Dictionary(a.map { ($0.lowercased(), $1) }, uniquingKeysWith: { a, _ in a }))
    }
    func parser(_ p: XMLParser, didEndElement e: String, namespaceURI: String?, qualifiedName: String?) { if skip > 0 { skip -= 1; return }; end(XMLStream.local(e).lowercased()) }
    func parser(_ p: XMLParser, foundCharacters s: String) { if skip == 0 { text += s } }
    func parser(_ p: XMLParser, foundCDATA d: Data) { if skip == 0 { text += String(data: d, encoding: .utf8) ?? "" } }
    func start(_ k: String, _ a: [String: String]) {}
    func end(_ k: String) {}
}

final class OSISReader: BibleXML {
    override var ignored: Set<String> { ["note", "title", "rdg", "revisiondesc", "figure", "catchword"] }
    private var verse: (code: String, c: Int, v: Int, end: Int?)?, inHeader = false, workDepth = 0, container = false
    private var header = "", names: [String: String] = [:]
    static func read(_ d: Data) throws -> Bible {
        let r = OSISReader(); try XMLStream.run(d, r); r.flush()
        return Bible(name: BibleCollector.clean(r.info["title"] ?? ""), abbreviation: r.info["id"] ?? "", language: r.info["language"] ?? "", books: r.out.books)
    }
    private func flush() { if let v = verse { out.add(v.code, v.c, v.v, end: v.end, text) }; verse = nil; text = "" }
    /// “Gen.1.1 Gen.1.2” or “Bible.KJV:Gen.1.1!a”
    private static func address(_ s: String) -> (String, Int, Int, Int?)? {
        let ids = s.split(separator: " ").map { ($0.split(separator: ":").last.map(String.init) ?? "").components(separatedBy: "!")[0].components(separatedBy: ".") }.filter { $0.count >= 3 }
        guard let a = ids.first, let c = n(a[1]), let v = n(a[2]) else { return nil }
        return (BibleBook.osis(a[0])?.code ?? BibleBook.find(a[0]).code ?? a[0].uppercased(), c, v, ids.count > 1 ? n(ids.last![2]) : nil)
    }
    override func parser(_ p: XMLParser, didStartElement e: String, namespaceURI: String?, qualifiedName: String?, attributes a: [String: String]) {
        if XMLStream.local(e) == "header" { inHeader = true }
        if inHeader { header = ""; if XMLStream.local(e) == "work" { workDepth += 1; if info["id"] == nil, let w = a["osisWork"] { info["id"] = w } }; return }
        if XMLStream.local(e) == "osisText", let l = a["xml:lang"] ?? a["lang"] { info["language"] = l }
        super.parser(p, didStartElement: e, namespaceURI: namespaceURI, qualifiedName: qualifiedName, attributes: a)
    }
    override func parser(_ p: XMLParser, foundCharacters s: String) { if inHeader { header += s } else { super.parser(p, foundCharacters: s) } }
    override func parser(_ p: XMLParser, didEndElement e: String, namespaceURI: String?, qualifiedName: String?) {
        if inHeader {
            switch XMLStream.local(e) { case "header": inHeader = false; case "title": if info["title"] == nil { info["title"] = header }; case "language": if info["language"] == nil { info["language"] = header.trimmingCharacters(in: .whitespacesAndNewlines) }; default: break }
            return
        }
        super.parser(p, didEndElement: e, namespaceURI: namespaceURI, qualifiedName: qualifiedName)
    }
    override func start(_ k: String, _ a: [String: String]) {
        switch k {
        case "verse":
            if a["eid"] != nil { flush(); return }
            flush()
            if let v = Self.address(a["osisid"] ?? a["sid"] ?? "") { verse = (v.0, v.1, v.2, v.3) }
            container = a["sid"] == nil
        case "chapter", "div": if a["eid"] == nil { flush() }
        case "p", "l", "lg", "lb", "q", "item", "row", "cell": if verse != nil { text += " " }
        default: break
        }
    }
    override func end(_ k: String) {
        // An empty element ends at once; its verse goes on until the next marker.
        switch k { case "verse": if container, !text.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty { flush() }; case "chapter", "div": break; case "p", "l", "lg": if verse != nil { text += " " }; default: break }
    }
}

final class ZefaniaReader: BibleXML {
    override var ignored: Set<String> { ["note", "caption", "prolog", "remark", "xref", "media"] }
    private var code: String?, chapter = 0, verse: (Int, Int?)?, inInfo = false
    static func read(_ d: Data) throws -> Bible {
        let r = ZefaniaReader(); try XMLStream.run(d, r)
        return Bible(name: BibleCollector.clean(r.info["title"] ?? r.info["biblename"] ?? ""), abbreviation: BibleCollector.clean(r.info["identifier"] ?? ""), language: BibleCollector.clean(r.info["language"] ?? ""), books: r.out.books)
    }
    private static let extra = [67: "JDT", 68: "WIS", 69: "TOB", 70: "SIR", 71: "BAR", 72: "1MA", 73: "2MA", 76: "MAN", 77: "3MA", 78: "4MA", 79: "LJE", 80: "1ES", 81: "2ES"]
    override func start(_ k: String, _ a: [String: String]) {
        switch k {
        case "xmlbible": info["biblename"] = a["biblename"]
        case "information": inInfo = true
        case "biblebook":
            // The name decides, because Russian files may number the epistles in their own order.
            let name = a["bname"] ?? "", number = Self.n(a["bnumber"]) ?? 0
            code = (name.isEmpty ? nil : BibleBook.find(name).code) ?? BibleBook.number(number)?.code ?? Self.extra[number] ?? a["bsname"].flatMap { BibleBook.find($0).code } ?? "X\(number)"
            if let code, !name.isEmpty { out.name(code, name) }
        case "chapter": chapter = Self.n(a["cnumber"]) ?? 0
        case "vers", "verse": let n = (a["vnumber"] ?? "").replacingOccurrences(of: "[–—,]", with: "-", options: .regularExpression).components(separatedBy: "-").map(Self.n); verse = (n.first ?? nil).map { ($0, n.count > 1 ? n.last! : nil) }; text = ""
        case "br": text += " "
        default: if inInfo { text = "" }
        }
    }
    override func end(_ k: String) {
        switch k {
        case "information": inInfo = false
        case "vers", "verse": if let code, let v = verse { out.add(code, chapter, v.0, end: v.1, text) }; verse = nil; text = ""
        default: if inInfo, info[k] == nil, !text.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty { info[k] = text }
        }
    }
}

/// `<bible><book number|name><chapter number><verse number>`, as published by several collections of public domain texts.
final class SimpleReader: BibleXML {
    override var ignored: Set<String> { ["note", "title", "heading"] }
    private var code: String?, chapter = 0, verse: Int?
    static func read(_ d: Data) throws -> Bible { let r = SimpleReader(); try XMLStream.run(d, r); return Bible(name: r.info["name"] ?? "", language: r.info["language"] ?? "", books: r.out.books) }
    private static func number(_ a: [String: String]) -> Int? { n(a["number"] ?? a["n"] ?? a["num"] ?? a["id"]) }
    override func start(_ k: String, _ a: [String: String]) {
        switch k {
        case "bible": info["name"] = a["translation"] ?? a["name"] ?? a["title"]; info["language"] = a["lang"] ?? a["language"]
        case "book", "b": let name = a["name"] ?? a["n"].flatMap { Int($0) == nil ? $0 : nil } ?? ""; code = (name.isEmpty ? nil : BibleBook.find(name).code) ?? Self.number(a).flatMap(BibleBook.number)?.code ?? (name.isEmpty ? nil : name.uppercased()); if let code, !name.isEmpty { out.name(code, name) }
        case "chapter", "c": chapter = Self.number(a) ?? 0
        case "verse", "v": verse = Self.number(a); text = ""
        default: break
        }
    }
    override func end(_ k: String) { if k == "verse" || k == "v" { if let code, let verse { out.add(code, chapter, verse, text) }; verse = nil; text = "" } }
}

enum SoftProjectorReader {
    static func read(_ text: String) -> Bible {
        var b = Bible(name: ""), c = BibleCollector(), codes: [String: String] = [:]
        text.enumerateLines { l, _ in
            if l.hasPrefix("##") {
                let p = l.components(separatedBy: "\t"); guard p.count > 1 else { return }
                if p[0] == "##Title:" { b.name = p[1].trimmingCharacters(in: .whitespaces) } else if p[0] == "##Abbreviation:" { b.abbreviation = p[1].trimmingCharacters(in: .whitespaces) }
                return
            }
            let p = l.split(separator: "\t", maxSplits: 4, omittingEmptySubsequences: false).map(String.init)
            if p.count == 3, let n = Int(p[0]) { let code = BibleBook.find(p[1]).code ?? BibleBook.number(n)?.code ?? "X\(n)"; codes[p[0]] = code; c.name(code, p[1]) }
            else if p.count == 5, let code = codes[p[1]], let ch = Int(p[2]), let v = Int(p[3]) { c.add(code, ch, v, p[4]) }
        }
        b.books = c.books
        return b
    }
}
