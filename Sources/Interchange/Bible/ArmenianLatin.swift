import Foundation

/// Armenian typed with Latin letters. Everybody does it a little differently: “Saxmos” and “Saghmos” are the same word.
/// Nothing is translated into Armenian. A typed word is compared with an Armenian one letter by letter, each of which may be written in several ways.
enum ArmenianLatin {
    /// How much of an Armenian word was typed. `opens`: up to the middle of a letter that takes two, “sag” of “saghmos”.
    enum Fit: Int, Comparable { case none, opens, begins, whole; static func < (a: Fit, b: Fit) -> Bool { a.rawValue < b.rawValue } }

    // MARK: Letters
    /// The usual ways first, then those that are only tried when nothing else fits: other habits, Western Armenian, letters left out.
    private static let ways: [(letters: String, usual: String, rare: String)] = [
        ("ա", "a", ""), ("բ", "b", "p"), ("գ", "g", "k q"), ("դ", "d", "t"), ("ե", "e ye", "i ie je"), ("զ", "z", "s"), ("ը", "y e @", "i u a -"), ("թ", "t th", "d"), ("ժ", "zh j", "z g"), ("ի", "i ee y", "e"),
        ("լ", "l", ""), ("խ", "x kh", "h k q"), ("ծ", "ts c tz", "dz s z"), ("կ", "k", "g c q"), ("հ", "h", "y j -"), ("ձ", "dz", "z ts tz j"), ("ղ", "gh x", "g l kh h r q"), ("ճ", "ch tch", "j c dj"), ("մ", "m", ""),
        ("յ", "y i j", "h -"), ("ն", "n", ""), ("շ", "sh", "s"), ("ո", "o vo", "u a"), ("չ", "ch", "c sh tch"), ("պ", "p", "b"), ("ջ", "j dj dzh", "ch g"), ("ռ", "r rr", ""), ("ս", "s", "z c"), ("վ", "v w", "f u"),
        ("տ", "t", "d th"), ("ր", "r", ""), ("ց", "c ts", "s ch tc tz"), ("փ", "p ph f", "b"), ("ք", "q k", "c kh g h"), ("օ", "o", ""), ("ֆ", "f", ""), ("և", "ev yev ew yew eu", "ef yef"),
        ("ու", "u ou oo", "o v w"), ("ույ", "oy", ""), ("յա", "ea ia a", ""), ("յո", "eo io", ""), ("յե", "e", ""), ("յի", "i", "")
    ]
    private struct Way { let letters: Int, typed: [UInt8] }
    /// For the first letter of a group: every way to write it, longer groups as well.
    private static func table(_ rare: Bool) -> [[(rest: [UInt16], way: Way)]] {
        var t = Array(repeating: [(rest: [UInt16], way: Way)](), count: count)
        for w in ways {
            let l = letters(armenian: w.letters)
            for s in ((w.usual + (rare ? " " + w.rare : "")).split(separator: " ")) { t[Int(l[0])].append((Array(l.dropFirst()), Way(letters: l.count, typed: s == "-" ? [] : Array(s.utf8)))) }
        }
        return t
    }
    private static let usual = table(false), all = table(true)

    /// Letters of an Armenian word in the spelling of `ArmenianSpelling.fold` as small numbers; others keep apart from them.
    static func letters(armenian s: some StringProtocol) -> [UInt16] { s.unicodeScalars.map { u in u.value >= 0x561 && u.value <= 0x588 ? UInt16(u.value - 0x561) : UInt16(count) + UInt16(truncatingIfNeeded: min(u.value, 0xF000)) } }
    private static let count = 0x588 - 0x561 + 1
    private static let vowels: Set<UInt16> = Set(letters(armenian: "աեէըիոօև")), marked: [Character: String] = ["š": "sh", "č": "ch", "ž": "zh", "ǰ": "j", "ł": "gh", "ġ": "gh", "ə": "@", "ë": "@", "ĕ": "@"]
    /// What was typed, in lower case and without accents. Nil if it is not Latin.
    static func typed(_ s: some StringProtocol) -> [UInt8]? {
        var out = "", hasLetters = false
        for c in s.lowercased().precomposedStringWithCanonicalMapping { out += marked[c] ?? String(c) }
        var bytes: [UInt8] = []
        for u in out.folding(options: .diacriticInsensitive, locale: nil).unicodeScalars {
            if (97...122).contains(u.value) || u == "@" { bytes.append(UInt8(u.value)); hasLetters = true } else if (48...57).contains(u.value) { bytes.append(UInt8(u.value)) } else if u.properties.isAlphabetic { return nil }
        }
        return hasLetters ? bytes : nil
    }

    // MARK: Comparing
    static func fit(_ typed: [UInt8], _ word: some StringProtocol, rare: Bool = false) -> Fit { letters(armenian: word).withUnsafeBufferPointer { fit(typed, $0, rare: rare) } }
    static func fit(_ typed: [UInt8], _ word: UnsafeBufferPointer<UInt16>, rare: Bool) -> Fit {
        guard !typed.isEmpty, !word.isEmpty else { return .none }
        let table = rare ? all : usual, small = UInt16(count)
        return typed.withUnsafeBufferPointer { t in
            func isConsonant(_ i: Int) -> Bool { word.indices.contains(i) && word[i] < small && !vowels.contains(word[i]) }
            func walk(_ i: Int, _ j: Int) -> Fit {
                if j == word.count { return i == t.count ? .whole : .none }
                if i == t.count { return .begins }
                var best = Fit.none
                if word[j] >= small { if word[j] - small == UInt16(t[i]) { best = walk(i + 1, j + 1) } } else {
                    for (rest, way) in table[Int(word[j])] {
                        guard rest.isEmpty || (j + rest.count < word.count && rest.indices.allSatisfy { word[j + 1 + $0] == rest[$0] }) else { continue }
                        var n = 0; while n < way.typed.count, i + n < t.count, way.typed[n] == t[i + n] { n += 1 }
                        if n == way.typed.count { best = max(best, walk(i + n, j + way.letters)) } else if i + n == t.count, n > 0 { best = max(best, .opens) }
                        if best == .whole { return best }
                    }
                    // One letter for a double one.
                    if j > 0, isConsonant(j), word[j] == word[j - 1] || (word[j - 1] == Self.t && word[j] == Self.th) { best = max(best, walk(i, j + 1)) }
                }
                guard rare, best < .begins else { return best }
                // The short sound nobody writes in Armenian, “tsnendots”, and a letter typed twice.
                if "yeiua@".utf8.contains(t[i]), isConsonant(j), j == 0 ? isConsonant(1) : isConsonant(j - 1) { best = max(best, walk(i + 1, j)) }
                if i > 0, t[i] == t[i - 1], i < 2 || t[i] != t[i - 2] { best = max(best, walk(i + 1, j)) }
                return best
            }
            return walk(0, 0)
        }
    }
    private static let t = letters(armenian: "տ")[0], th = letters(armenian: "թ")[0]
}
