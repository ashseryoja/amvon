import Foundation

/// Kinds of song section that are recognised in pasted text, in English, Russian and Armenian.
public enum SectionKind: String, CaseIterable, Sendable {
    case verse = "Verse", preChorus = "Pre-chorus", chorus = "Chorus", bridge = "Bridge", intro = "Intro", interlude = "Interlude", tag = "Tag", ending = "Ending"
    /// Whole words. Matching ignores case and treats ё as е.
    var words: [String] {
        switch self {
        case .verse: ["verse", "strophe", "stanza", "куплет", "строфа", "стих", "տուն", "քառյակ", "քառատող"]
        case .preChorus: ["pre-chorus", "prechorus", "pre chorus", "предприпев", "пред-припев", "пре-припев", "препев", "նախակրկներգ"]
        case .chorus: ["chorus", "refrain", "припев", "рефрен", "կրկներգ"]
        case .bridge: ["bridge", "бридж", "мост", "կամուրջ", "բրիջ"]
        case .intro: ["intro", "introduction", "вступление", "интро", "նախանվագ", "ներածություն"]
        case .interlude: ["interlude", "instrumental", "solo", "проигрыш", "интерлюдия", "соло", "инструментал", "միջնախաղ", "նվագ"]
        case .tag: ["tag", "vamp", "тег", "тэг"]
        case .ending: ["ending", "outro", "coda", "концовка", "окончание", "кода", "аутро", "վերջաբան", "վերջ", "ավարտ"]
        }
    }
    /// Accepted only in brackets, with a number or with a colon, because they could be ordinary text.
    var shortForms: [String] {
        switch self {
        case .verse: ["v", "к", "куп", "տ"]; case .preChorus: ["pc"]; case .chorus: ["c", "ch", "п", "пр", "прип", "կրկ", "կրկն", "կր"]
        case .bridge: ["b", "br", "бр"]; case .intro: ["i"]; case .interlude: ["инстр"]; case .tag: ["t"]; case .ending: ["e", "end", "конец"]
        }
    }
}

public struct LyricOptions: Codable, Equatable, Sendable {
    public enum Pairing: String, Codable, CaseIterable, Sendable {
        case alphabet, lines, blocks, separate
        public var title: String { switch self { case .alphabet: "Sort by alphabet"; case .lines: "Every other line"; case .blocks: "Every other block"; case .separate: "Two texts" } }
        public var help: String {
            switch self {
            case .alphabet: "Each line goes to a box by its letters: Armenian, Cyrillic or Latin."
            case .lines: "Lines alternate: first language, second language."
            case .blocks: "Blocks separated by blank lines alternate between the languages."
            case .separate: "Paste the second language into its own field, divided the same way."
            }
        }
    }
    public var twoLanguages = false, pairing = Pairing.alphabet, firstBox = "Original", secondBox = "Armenian"
    /// 0 keeps the slides as divided by blank lines.
    public var linesPerSlide = 0, recognisesGroups = true
    public init() {}
}

/// Song text divided into groups and slides, before any styling.
public struct LyricDeck: Equatable, Sendable {
    public struct Section: Equatable, Sendable {
        public var name: String
        /// One text per box.
        public var slides: [[String]]
        public init(name: String, slides: [[String]]) { self.name = name; self.slides = slides }
    }
    public var title: String?
    public var boxes: [String]
    public var sections: [Section] = []
    /// Indexes of `sections` in singing order when the text repeats a group by its name alone.
    public var order: [Int]?
    public var slideCount: Int { sections.reduce(0) { $0 + $1.slides.count } }
}

public enum LyricParser {
    struct Header: Equatable { var kind: SectionKind; var number: Int?; var rest = "" }
    enum Script { case armenian, cyrillic, latin, other }

    public static func parse(_ text: String, second: String = "", options o: LyricOptions = LyricOptions()) -> LyricDeck {
        let two = o.twoLanguages
        var (title, raw) = sections(text, options: o)
        if two, o.pairing == .separate {
            let other = sections(second, options: o).1
            for i in raw.indices {
                let twin = other.first { $0.name != nil && $0.name == raw[i].name && $0.occurrence == raw[i].occurrence } ?? (other.indices.contains(i) ? other[i] : nil)
                raw[i].second = twin?.blocks ?? []
            }
        }
        var deck = LyricDeck(title: title, boxes: two ? [o.firstBox, o.secondBox] : [o.firstBox])
        let armenianFirst = o.secondBox.caseInsensitiveCompare("Armenian") != .orderedSame && o.firstBox.caseInsensitiveCompare("Armenian") == .orderedSame
        let firstScript = two && o.pairing == .alphabet ? leadingScript(raw, armenianFirst: armenianFirst) : .other
        var order: [Int] = [], used: Set<String> = [], repeats = false
        for s in raw {
            let slides = two ? paired(s, o, firstScript) : s.blocks.map { [$0] }
            let texts = slides.flatMap { chunk($0, o.linesPerSlide) }.map { $0.map { $0.joined(separator: "\n") } }.filter { !$0.allSatisfy(\.isEmpty) }
            if let name = s.name, let i = deck.sections.firstIndex(where: { $0.name == name || (s.base != nil && $0.name.hasPrefix(s.base! + " ") && $0.slides == texts) }), texts.isEmpty || deck.sections[i].slides == texts {
                order.append(i); repeats = true // the group is only named, or written out again
                continue
            }
            guard !texts.isEmpty else { continue }
            var name = s.name ?? (used.isEmpty ? "Verse 1" : "Verse"), n = 2
            if used.contains(name) || name == "Verse" {
                let base = name.replacingOccurrences(of: " \\d+$", with: "", options: .regularExpression)
                if base == "Verse" { n = 1 }
                repeat { name = "\(base) \(n)"; n += 1 } while used.contains(name)
            }
            used.insert(name)
            order.append(deck.sections.count)
            deck.sections.append(.init(name: name, slides: texts))
        }
        if repeats { deck.order = order }
        return deck
    }

    // MARK: Dividing the text
    private struct Raw { var name: String?; var base: String?; var occurrence = 0; var blocks: [[String]] = []; var second: [[String]] = [] }
    private static func sections(_ text: String, options o: LyricOptions) -> (String?, [Raw]) {
        let clean = text.replacingOccurrences(of: "\r\n", with: "\n").replacingOccurrences(of: "\r", with: "\n").replacingOccurrences(of: "\u{2028}", with: "\n")
            .replacingOccurrences(of: "\u{2029}", with: "\n\n").replacingOccurrences(of: "\u{0C}", with: "\n\n").replacingOccurrences(of: "\u{FEFF}", with: "").replacingOccurrences(of: "\u{A0}", with: " ")
        var out: [Raw] = [Raw()], block: [String] = [], counts: [String: Int] = [:], sawHeader = false
        func flush() { if !block.isEmpty { out[out.count - 1].blocks.append(block); block = [] } }
        func start(_ h: Header) {
            flush()
            let base = h.kind.rawValue, name = h.number.map { "\(base) \($0)" } ?? base
            out.append(Raw(name: name, base: base, occurrence: counts[name, default: 0])); counts[name, default: 0] += 1
            sawHeader = true
            if !h.rest.isEmpty { block.append(h.rest) }
        }
        for line in clean.components(separatedBy: "\n") {
            let l = line.trimmingCharacters(in: .whitespaces)
            if l.isEmpty { flush() }
            else if o.recognisesGroups, let h = header(l, startsBlock: block.isEmpty) { start(h) }
            else { block.append(l) }
        }
        flush()
        var title: String?
        // A lone first line before the first group is the name of the song.
        if sawHeader, out[0].blocks.count == 1, out[0].blocks[0].count == 1 { title = out[0].blocks[0][0]; out.removeFirst() }
        if out.first?.name == nil, out.first?.blocks.isEmpty == true { out.removeFirst() }
        return (title, out)
    }

    static func header(_ line: String, startsBlock: Bool = true) -> Header? {
        guard line.count <= 200 else { return nil }
        var s = line.lowercased().replacingOccurrences(of: "ё", with: "е")
        // Repeat marks say nothing about the group.
        s = s.replacingOccurrences(of: "[\\[(]?\\s*(?:[xх×]\\s*\\d{1,2}|\\d{1,2}\\s*[xх×]|\\d{1,2}\\s*(?:раза?|անգամ))\\s*[\\])]?\\s*:?\\s*$", with: "", options: .regularExpression).trimmingCharacters(in: .whitespaces)
        let bracketed = s.range(of: "^[\\[({<*].*[\\])}>*]\\s*[:.]?$", options: .regularExpression) != nil
        let colon = s.hasSuffix(":") || s.hasSuffix("՝") || s.hasSuffix("։")
        s = s.trimmingCharacters(in: CharacterSet(charactersIn: "[](){}<>*:.-–—՝։ #\t"))
        if !s.isEmpty, let h = name(s, allowShort: bracketed || colon) { return h }
        // “Chorus: first line of the text”
        if let i = line.firstIndex(where: { ":՝".contains($0) }), line.distance(from: line.startIndex, to: i) <= 24 {
            let rest = line[line.index(after: i)...].trimmingCharacters(in: .whitespaces)
            let before = line[..<i].lowercased().replacingOccurrences(of: "ё", with: "е").trimmingCharacters(in: CharacterSet(charactersIn: "[](){}<>*. "))
            if !rest.isEmpty, var h = name(before, allowShort: true) { h.rest = rest; return h }
        }
        // “1. First line of the verse”, as printed in hymn books
        if startsBlock, let r = line.range(of: "^\\d{1,2}\\s*[.)]\\s*", options: .regularExpression), let n = Int(line[r].prefix { $0.isNumber }), (1...30).contains(n) {
            return Header(kind: .verse, number: n, rest: String(line[r.upperBound...]).trimmingCharacters(in: .whitespaces))
        }
        return nil
    }
    private static let patterns: [(SectionKind, NSRegularExpression, NSRegularExpression)] = SectionKind.allCases.map { k in
        func re(_ words: [String], number: String) -> NSRegularExpression {
            let w = words.sorted { $0.count > $1.count }.map(NSRegularExpression.escapedPattern(for:)).joined(separator: "|")
            return try! NSRegularExpression(pattern: "^(?:(\\d{1,2})\\s*[-‑.]?\\s*(?:st|nd|rd|th|й|ый|ой|я|ая|е|ое|րդ|ին)?\\s+)?(?:\(w))\\.?\\s*(?:№|#|n)?\\s*\(number)$")
        }
        let n = "(\\d{1,2}|i{1,3}|iv|v|vi{0,3}|[abcабв])?(?:\\s*[-‑]?\\s*(?:й|я|րդ))?"
        return (k, re(k.words, number: n), re(k.words + k.shortForms, number: "(\\d{1,2})?"))
    }
    private static func name(_ s: String, allowShort: Bool) -> Header? {
        let all = NSRange(s.startIndex..., in: s)
        func group(_ m: NSTextCheckingResult, _ i: Int) -> String? { Range(m.range(at: i), in: s).map { String(s[$0]) } }
        func number(_ t: String?) -> Int? {
            guard let t else { return nil }
            return Int(t) ?? ["i": 1, "ii": 2, "iii": 3, "iv": 4, "v": 5, "vi": 6, "vii": 7, "viii": 8, "a": 1, "b": 2, "c": 3, "а": 1, "б": 2, "в": 3][t]
        }
        for (k, full, _) in patterns { if let m = full.firstMatch(in: s, range: all) { return Header(kind: k, number: number(group(m, 1)) ?? number(group(m, 2))) } }
        for (k, _, short) in patterns {
            guard let m = short.firstMatch(in: s, range: all) else { continue }
            let n = number(group(m, 1)) ?? number(group(m, 2))
            if allowShort || (n != nil && s.count <= 4 && s.first!.isASCII) { return Header(kind: k, number: n) }
        }
        return nil
    }

    // MARK: Two languages
    static func script(_ s: String) -> Script {
        var a = 0, c = 0, l = 0
        for u in s.unicodeScalars {
            switch u.value { case 0x531...0x588, 0xFB13...0xFB17: a += 1; case 0x400...0x52F: c += 1; case 0x41...0x5A, 0x61...0x7A, 0xC0...0x24F: l += 1; default: break }
        }
        let m = max(a, c, l)
        return m == 0 ? .other : m == a ? .armenian : m == c ? .cyrillic : .latin
    }
    /// The alphabet whose lines go into the first box.
    private static func leadingScript(_ s: [Raw], armenianFirst: Bool) -> Script {
        let scripts = s.flatMap { $0.blocks.flatMap { $0 } }.map(script).filter { $0 != .other }
        if scripts.contains(.armenian) { return armenianFirst ? .armenian : scripts.first { $0 != .armenian } ?? .latin }
        return scripts.first ?? .latin
    }
    private static func paired(_ s: Raw, _ o: LyricOptions, _ first: Script) -> [[[String]]] {
        func rows(_ a: [[String]], _ b: [[String]]) -> [[[String]]] { (0..<max(a.count, b.count)).map { [a.indices.contains($0) ? a[$0] : [], b.indices.contains($0) ? b[$0] : []] } }
        switch o.pairing {
        case .separate: return rows(s.blocks, s.second)
        case .blocks: return stride(from: 0, to: s.blocks.count, by: 2).map { [s.blocks[$0], s.blocks.indices.contains($0 + 1) ? s.blocks[$0 + 1] : []] }
        case .lines: return s.blocks.map { b in [b.enumerated().filter { $0.offset % 2 == 0 }.map(\.element), b.enumerated().filter { $0.offset % 2 == 1 }.map(\.element)] }
        case .alphabet:
            var out: [[[String]]] = []
            for b in s.blocks {
                var one: [String] = [], two: [String] = [], last = 0
                for l in b { // lines without letters stay with the line above
                    let k = script(l); let box = k == .other ? last : isFirst(k, first) ? 0 : 1
                    if box == 0 { one.append(l) } else { two.append(l) }
                    last = box
                }
                // A block in one language followed by a block in the other is one slide.
                if var p = out.last, p[0].isEmpty != p[1].isEmpty, one.isEmpty != two.isEmpty, p[0].isEmpty != one.isEmpty {
                    if one.isEmpty { p[1] = two } else { p[0] = one }
                    out[out.count - 1] = p
                } else { out.append([one, two]) }
            }
            return out
        }
    }
    /// With Armenian in the text only it is told apart, so a Latin word inside a Russian song stays in place.
    private static func isFirst(_ s: Script, _ first: Script) -> Bool {
        if first == .armenian { return s == .armenian }
        return s != .armenian && (s == first || first == .other)
    }
    /// Divides one slide into several with at most `n` lines, keeping the languages together.
    private static func chunk(_ boxes: [[String]], _ n: Int) -> [[[String]]] {
        guard n > 0 else { return [boxes] }
        let count = boxes.map { ($0.count + n - 1) / n }.max() ?? 1
        guard count > 1 else { return [boxes] }
        return (0..<count).map { i in boxes.map { b in
            // A shorter translation is spread over the same number of slides.
            let per = (b.count + n - 1) / n == count ? n : max(1, Int((Double(b.count) / Double(count)).rounded(.up)))
            let from = i * per
            return from < b.count ? Array(b[from..<min(from + per, b.count)]) : []
        } }
    }
}
