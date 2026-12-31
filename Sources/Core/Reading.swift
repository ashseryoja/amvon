import Foundation
import ProFormat

/// Reads saved lists piece by piece. What another version of Amvon wrote differently gets its usual value; only what makes no sense at all is left out, never the whole list.
enum Reading {
    struct NotAList: LocalizedError { var errorDescription: String? { "The file is damaged." } }
    /// `blanks`: records whose values stand in for missing ones. `lost`: how many entries had to be left out.
    static func list<T: Codable>(_ data: Data, as: T.Type, blanks: [T] = []) throws -> (items: [T], lost: Int) {
        let d = JSONDecoder()
        if let all = try? d.decode([T].self, from: data) { return (all, 0) }
        guard let raw = try? JSONSerialization.jsonObject(with: data) as? [Any] else { throw NotAList() }
        let usual = blanks.compactMap(Self.record) + Self.usual
        var items: [T] = [], lost = 0
        for r in raw { let (v, n) = mend(r, as: T.self, usual); lost += n; if let v { items.append(v) } }
        return (items, lost)
    }

    /// Decodes one entry, and after each complaint puts right the place it names.
    private static func mend<T: Decodable>(_ raw: Any, as: T.Type, _ usual: [[String: Any]]) -> (T?, Int) {
        var value = raw, lost = 0, tried: Set<String> = []
        for _ in 0..<500 {
            guard let data = try? JSONSerialization.data(withJSONObject: value, options: .fragmentsAllowed) else { return (nil, lost + 1) }
            var path: [CodingKey]
            do { return (try JSONDecoder().decode(T.self, from: data), lost) }
            catch DecodingError.keyNotFound(let k, let c) { path = c.codingPath + [k] }
            catch DecodingError.typeMismatch(_, let c), DecodingError.valueNotFound(_, let c), DecodingError.dataCorrupted(let c) { path = c.codingPath }
            catch { return (nil, lost + 1) }
            let name = path.map(\.stringValue).joined(separator: "\n")
            // The usual value first. If that did not help, the entry it stands in goes, and only then the one around that.
            if tried.insert(name).inserted, let k = path.last, k.intValue == nil, change(&value, path.dropLast(), { o in
                guard var d = o as? [String: Any], let v = k.stringValue == "id" ? UUID().uuidString : fallback(k.stringValue, for: d, usual) else { return false }
                d[k.stringValue] = v; o = d; return true
            }) { continue }
            guard let i = path.lastIndex(where: { $0.intValue != nil }), change(&value, path[..<i], { o in
                guard var a = o as? [Any], let n = path[i].intValue, a.indices.contains(n) else { return false }
                // A dictionary with keys that are not text is stored as key, value, key, value.
                if n % 2 == 1, a.count % 2 == 0, a[n - 1] is String, !(a[n] is String) { a.removeSubrange(n - 1...n) } else { a.remove(at: n) }
                o = a; return true
            }) else { return (nil, lost + 1) }
            lost += 1
        }
        return (nil, lost + 1)
    }
    private static func change<P: Collection>(_ v: inout Any, _ path: P, _ f: (inout Any) -> Bool) -> Bool where P.Element == CodingKey {
        guard let k = path.first else { return f(&v) }
        if let n = k.intValue, var a = v as? [Any] { guard a.indices.contains(n) else { return false }; let ok = change(&a[n], path.dropFirst(), f); v = a; return ok }
        guard var d = v as? [String: Any], var inner = d[k.stringValue] else { return false }
        let ok = change(&inner, path.dropFirst(), f); d[k.stringValue] = inner; v = d; return ok
    }
    /// The value of `key` in the record that resembles `d` most.
    private static func fallback(_ key: String, for d: [String: Any], _ usual: [[String: Any]]) -> Any? {
        func likeness(_ u: [String: Any]) -> Int { d.keys.reduce(0) { $0 + (u[$1] == nil ? -1 : 2) } - u.count }
        return usual.filter { u in u[key] != nil && d.keys.contains { $0 != key && u[$0] != nil } }.max { likeness($0) < likeness($1) }?[key]
    }
    private static func record<T: Encodable>(_ v: T) -> [String: Any]? { (try? JSONEncoder().encode(v)).flatMap { try? JSONSerialization.jsonObject(with: $0) as? [String: Any] } }
    /// One of each record of the workspace, as new.
    private static let usual: [[String: Any]] = [
        record(Playlist(name: "")), record(PlaylistItem(name: "", content: .placeholder)), record(MediaPlaylist(name: "")), record(MediaItem(name: "", path: "", kind: .image)), record(DJRules()),
        record(TimerSpec(name: "", kind: .countdown(seconds: 300))), record(PropSpec(name: "", slide: Data())), record(MacroSpec(name: "")), record(ClearGroupSpec(name: "", layers: [])),
        record(ScreenSpec(name: "")), record(OutputTarget()), record(NDISignal()), record(LookSpec(name: "")), record(LookSpec.Screen()), record(MaskSpec(name: "", slide: Data())),
        record(StageLayoutSpec(name: "")), record(StageLayoutSpec.Box(.clock, frame: ProRect(0, 0, 400, 200))), record(NamedColor("", ProColor(0.4, 0.4, 0.45))), record(Transition()), record(MediaRules()),
    ].compactMap { $0 }
}
