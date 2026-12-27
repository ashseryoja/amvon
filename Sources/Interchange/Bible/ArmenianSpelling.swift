import Foundation

/// Writes the old and the new Armenian spelling one way, so that a word typed in either finds the other: Աստուած = Աստված, մօտ = մոտ, լոյս = լույս.
/// The result is only for comparing, never for showing.
enum ArmenianSpelling {
    private static let consonants = Set("բգդզթժլխծկհձղճմնշչպջռսվտրցփքֆ".unicodeScalars), vowels = Set("աեէըիոօ".unicodeScalars)
    static func isArmenian(_ u: Unicode.Scalar) -> Bool { (0x531...0x556).contains(u.value) || (0x561...0x588).contains(u.value) } // letters, not the marks between them

    /// One word in lower case, without punctuation.
    static func fold(_ w: [Unicode.Scalar]) -> [Unicode.Scalar] {
        var o: [Unicode.Scalar] = [], i = 0
        o.reserveCapacity(w.count + 2)
        while i < w.count {
            let next = i + 1 < w.count ? w[i + 1] : nil, after = i + 2 < w.count ? w[i + 2] : nil
            var used = 2
            switch (w[i], next) {
            case ("ե", "ւ"), ("ե", "վ"): o.append("և")
            case ("ե", "ա"): o += ["յ", "ա"]
            case ("ե", "օ"): o += ["յ", "ո"]
            case ("ա", "ւ"): o += ["ա", "վ"]
            case ("ի", "ւ"): if after == nil || vowels.contains(after!) || o.suffix(3) == ["հ", "ո", "վ"] { o += ["ի", "վ"] } else { o += ["յ", "ո", "ւ"] }
            case ("ո", "ւ"): if let after, after != "ը", vowels.contains(after), let last = o.last, consonants.contains(last) { o.append("վ") } else { o += ["ո", "ւ"] }
            case ("ո", "յ"): if let after, consonants.contains(after) { o += ["ո", "ւ", "յ"] } else { o += ["ո", "յ"] }
            case ("ւ", _): o.append("վ"); used = 1
            case ("է", _): o.append("ե"); used = 1
            case ("օ", _): o.append(i == 0 ? "օ" : "ո"); used = 1
            default: o.append(w[i]); used = 1
            }
            i += used
        }
        if o.first == "յ" { o[0] = "հ" } // Յիսուս = Հիսուս
        if o.count > 3, o.last == "յ", ["ա", "ո"].contains(o[o.count - 2]) { o.removeLast() } // ծառայ = ծառա
        return o
    }
    static func fold(_ word: String) -> String { String(String.UnicodeScalarView(fold(Array(word.unicodeScalars)))) }

    /// What the beginning of a word may look like once the rest is typed: “աստու” goes on as “աստված”.
    static func beginnings(_ word: String) -> [String] {
        var out = [fold(word)]
        for (tail, extra) in [("ա", 1), ("ն", 1), ("ւ", 0), ("ւն", 1), ("ւա", 1)] {
            let f = String(fold(word + tail).unicodeScalars.dropLast(extra))
            if !f.isEmpty, !out.contains(where: { f.hasPrefix($0) }) { out.append(f) }
        }
        return out
    }
}
