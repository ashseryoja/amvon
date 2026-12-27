import Foundation
import AppKit
import Core

/// Reads the sound of a QLab workspace: its groups become DJ playlists. The file itself is never changed.
/// It is a keyed archive. Its objects are looked at as plain data, so nothing stored in it is ever brought to life.
enum QLabFile {
    struct Playlist: Equatable { var name: String, rules: DJRules, shuffles = false, repeats = false, items: [MediaItem] = [] }
    enum Failure: LocalizedError { case unreadable, noSound
        var errorDescription: String? { switch self { case .unreadable: "This is not a QLab workspace Amvon can read."; case .noSound: "This QLab workspace has no audio cues in it." } } }

    static func read(_ url: URL) throws -> [Playlist] {
        guard let data = try? Data(contentsOf: url), let outer = Archive(data)?.root else { throw Failure.unreadable }
        // The cues are an archive inside the archive.
        guard let root = outer.entry("cueLists") ?? outer["cueLists"], let lists = root.data.flatMap(Archive.init)?.root ?? Optional(root) else { throw Failure.unreadable }
        let folder = url.deletingLastPathComponent()
        // QLab keeps its cue lists in one more group, without a name.
        let whole = Cue(lists, folder), isWrapped = whole.name.isEmpty && !whole.cues.isEmpty && whole.cues.allSatisfy(\.isGroup)
        let top = lists["cues"] == nil ? lists.list : isWrapped ? whole.cues.map(\.node) : [lists]
        var out: [Playlist] = []
        for l in top { gather(Cue(l, folder), into: &out) }
        guard !out.isEmpty else { throw Failure.noSound }
        return out
    }

    // MARK: Cues to playlists
    private struct Cue {
        let node: Archived, kind: String, id: String, folder: URL, cues: [Cue]
        init(_ n: Archived, _ f: URL) { var seen: Set<Int> = []; self.init(n, f, &seen, 0) }
        /// A cue lies in one place only. Without this a damaged file, where a group holds itself, would be read for ever.
        private init(_ n: Archived, _ f: URL, _ seen: inout Set<Int>, _ depth: Int) {
            node = n; folder = f; kind = n.className; id = n["uniqueID"]?.text ?? ""; seen.insert(n.ref); var inside: [Cue] = []
            if depth <= 40 { for c in n["cues"]?.list ?? [] where !seen.contains(c.ref) { inside.append(Cue(c, f, &seen, depth + 1)) } }
            cues = inside
        }
        var isGroup: Bool { kind == "GroupCue" || kind == "CueList" || !cues.isEmpty }
        var name: String { node["name"]?.text ?? "" }
        var sounds: [Cue] { cues.filter { $0.kind == "AudioCue" } }
        func number(_ k: String) -> Double? { node[k]?.number }
        func isOn(_ k: String) -> Bool { number(k) == 1 }
        /// Something else fades away before the sound starts: this is an interruption.
        var interrupts: Bool { guard let s = cues.firstIndex(where: { $0.kind == "AudioCue" }), let f = cues.firstIndex(where: { $0.kind == "FadeCue" }) else { return false }; return f < s }
        var fade: Double? { cues.first { $0.kind == "FadeCue" }.flatMap { $0.number("duration") ?? $0.node["fade"]?["duration"]?.number }.map { min(600, max(0, $0)) } }
        func holds(_ target: String?) -> Bool { target.map { t in id == t || cues.contains { $0.holds(t) } } ?? false }
        var shortcut: KeyShortcut? {
            guard isOn("useHotKey"), let h = node["hotKey"], let code = h["QLActionKeyKeyCode"]?.number, code >= 0, code < 256 else { return nil }
            var f: NSEvent.ModifierFlags = []
            for (k, m) in [("Command", NSEvent.ModifierFlags.command), ("Shift", .shift), ("Option", .option), ("Control", .control)] where h["QLActionKey\(k)"]?.number == 1 { f.insert(m) }
            let s = KeyShortcut(Int(code), f)
            return s.isAllowed ? s : nil
        }
        /// The sound of an audio cue as a track, with its start, end and level.
        var track: MediaItem? {
            guard let f = node["fileTarget"] else { return nil }
            let near = f["relativePath"]?.text.map { folder.appendingPathComponent($0).standardizedFileURL }, known = f["lastKnownPath"]?.text.map { URL(fileURLWithPath: $0) }
            let exists = { (u: URL) in FileManager.default.fileExists(atPath: u.path) }
            guard let u = [near, known].compactMap({ $0 }).first(where: exists) ?? known ?? near else { return nil }
            var i = MediaItem(name: name.isEmpty ? u.deletingPathExtension().lastPathComponent : name, path: u.path, kind: .audio)
            i.playback = .next
            let length = number("lastSeenFileDuration") ?? 0
            if let s = number("startTime"), s > 0.01, length <= 0 || s < length { i.inPoint = s }
            if let e = number("endTime"), e > i.inPoint + 0.05, length <= 0 || e < length - 0.05 { i.outPoint = e }
            if let main = node["levels"]?["entries"]?.list.first(where: { $0["row"]?.number == 0 && $0["column"]?.number == 0 })?["initialLevel"]?.number { i.volume = min(1, max(0, main)) }
            return i
        }
    }
    private static func gather(_ g: Cue, into out: inout [Playlist], isTop: Bool = true) {
        let groups = g.cues.filter(\.isGroup), sounds = g.sounds.compactMap(\.track)
        // One group for each interruption, all in a group of their own: that is one playlist with one rule.
        let parts = groups.filter { !$0.sounds.isEmpty }
        if !isTop, sounds.isEmpty, parts.count > 1, parts.count == groups.count, parts.allSatisfy({ $0.interrupts && $0.sounds.count == 1 }) {
            var r = DJRules(.back); r.fade = parts.first?.fade ?? r.fade; r.shortcut = g.shortcut
            let items = parts.compactMap { p -> MediaItem? in p.sounds[0].track }
            if !items.isEmpty { out.append(Playlist(name: g.name, rules: r, shuffles: true, items: items)) }
            return
        }
        // Sounds that lie loose in a cue list come after its groups.
        if isTop { for x in groups { gather(x, into: &out, isTop: false) } }
        if !sounds.isEmpty {
            let mode = g.number("groupMode") ?? 0, again = g.cues.contains { $0.kind == "StartCue" && g.holds($0.node["cueTargetUniqueID"]?.text) } || g.isOn("playlistLoop")
            let runsOn = mode == 6 || again || g.sounds.dropLast().contains { ($0.number("continueMode") ?? 0) > 0 }
            var r = DJRules(g.interrupts ? .back : runsOn && !isTop ? .next : .stop)
            if let f = g.fade, g.interrupts { r.fade = f }
            r.crossfade = g.isOn("playlistCrossfade") ? min(600, max(0, g.number("playlistCrossfadeDuration") ?? 3)) : 0
            r.shortcut = isTop ? nil : g.shortcut
            out.append(Playlist(name: g.name.isEmpty ? "QLab" : g.name, rules: r, shuffles: g.isOn("playlistShuffle") || mode == 4, repeats: again, items: sounds))
        }
        if !isTop { for x in groups { gather(x, into: &out, isTop: false) } }
    }
}

/// One object of a keyed archive.
struct Archived {
    fileprivate let archive: Archive, ref: Int, value: BinaryList.Value
    /// A property of an object.
    subscript(key: String) -> Archived? { guard case .map(let m) = value, let v = m[key] else { return nil }; return archive.follow(v) }
    /// A value of an archived dictionary with text keys.
    func entry(_ key: String) -> Archived? {
        guard case .map(let m) = value, let k = m["NS.keys"], let o = m["NS.objects"], case .array(let keys)? = archive.list.object(k), case .array(let objects)? = archive.list.object(o) else { return nil }
        return zip(keys, objects).first { archive.follow($0.0)?.text == key }.flatMap { archive.follow($0.1) }
    }
    /// The members of an archived array, or the values of a dictionary.
    var list: [Archived] { guard case .map(let m) = value, let o = m["NS.objects"], case .array(let a)? = archive.list.object(o) else { return [] }; return a.compactMap(archive.follow) }
    var text: String? { text(3) }
    /// A text may be wrapped in an object. In a damaged file the wrapping may lead back to itself, so it ends after a few steps; the same goes for data.
    private func text(_ steps: Int) -> String? {
        if case .text(let s) = value { return s == "$null" ? nil : s }
        return steps == 0 ? nil : self["NS.string"]?.text(steps - 1) ?? self["NSString"]?.text(steps - 1)
    }
    var number: Double? { if case .number(let n) = value, n.isFinite { n } else { nil } }
    var data: Data? { data(3) }
    private func data(_ steps: Int) -> Data? { if case .data(let d) = value { d } else if steps == 0 { nil } else { self["NS.data"]?.data(steps - 1) } }
    var className: String { self["$class"]?["$classname"]?.text ?? "" }
}
final class Archive {
    fileprivate let list: BinaryList
    private var objects: [Int] = []
    fileprivate(set) var root: Archived?
    init?(_ d: Data) {
        guard let l = BinaryList(d), case .map(let top)? = l.object(l.top), let o = top["$objects"], case .array(let all)? = l.object(o), let t = top["$top"], case .map(let start)? = l.object(t) else { return nil }
        list = l; objects = all
        guard let r = start["root"] ?? start.values.first, let found = follow(r) else { return nil }
        root = found
    }
    fileprivate func follow(_ ref: Int) -> Archived? {
        guard let v = list.object(ref) else { return nil }
        if case .link(let i) = v { return objects.indices.contains(i) ? list.object(objects[i]).map { Archived(archive: self, ref: objects[i], value: $0) } : nil }
        return Archived(archive: self, ref: ref, value: v)
    }
}
/// A binary property list, read object by object. The system's own reader hides the links between archived objects.
final class BinaryList {
    enum Value { case none, number(Double), text(String), data(Data), link(Int), array([Int]), map([String: Int]) }
    private let bytes: [UInt8], offsets: [Int], refSize: Int
    let top: Int
    private var known: [Int: Value] = [:]
    init?(_ d: Data) {
        let bytes = [UInt8](d)
        guard bytes.count > 40, bytes.starts(with: Array("bplist00".utf8)) else { return nil }
        let number = { (at: Int, n: Int) in Self.number(bytes, at, n) }
        let end = bytes.count - 32, width = Int(bytes[end + 6])
        guard let count = number(end + 8, 8), let first = number(end + 16, 8), let table = number(end + 24, 8), count > 0, count < bytes.count, table > 0, table < end else { return nil }
        refSize = Int(bytes[end + 7]); top = first
        var list: [Int] = []; list.reserveCapacity(count)
        for i in 0..<count { guard let o = number(table + i * width, width), o < end else { return nil }; list.append(o) }
        offsets = list; self.bytes = bytes
    }
    private static func number(_ b: [UInt8], _ at: Int, _ n: Int) -> Int? { guard n > 0, n <= 8, at >= 0, n <= b.count, at <= b.count - n else { return nil }; return Int(truncatingIfNeeded: b[at..<at + n].reduce(UInt64(0)) { $0 << 8 | UInt64($1) }) }
    private func number(_ at: Int, _ n: Int) -> Int? { Self.number(bytes, at, n) }
    private func refs(_ at: Int, _ n: Int) -> [Int]? { guard n >= 0, refSize > 0, n <= bytes.count / refSize else { return nil }; var out: [Int] = []; for i in 0..<n { guard let r = number(at + i * refSize, refSize) else { return nil }; out.append(r) }; return out }
    func object(_ ref: Int) -> Value? {
        if let v = known[ref] { return v }
        let v = read(ref); known[ref] = v; return v
    }
    private func isText(_ ref: Int) -> Bool { offsets.indices.contains(ref) && bytes.indices.contains(offsets[ref]) && [5, 6].contains(bytes[offsets[ref]] >> 4) }
    private func read(_ ref: Int) -> Value? {
        guard offsets.indices.contains(ref) else { return nil }
        var at = offsets[ref]; guard bytes.indices.contains(at) else { return nil }
        let kind = bytes[at] >> 4; var n = Int(bytes[at] & 15); at += 1
        if n == 15, [4, 5, 6, 10, 12, 13].contains(kind) {
            guard bytes.indices.contains(at) else { return nil }
            let w = 1 << Int(bytes[at] & 15); guard let long = number(at + 1, w), long >= 0 else { return nil }
            n = long; at += 1 + w
        }
        func piece(_ c: Int) -> ArraySlice<UInt8>? { c >= 0 && c <= bytes.count - at ? bytes[at..<at + c] : nil }
        switch kind {
        case 0: return n == 8 ? .number(0) : n == 9 ? .number(1) : Value.none
        case 1: let w = 1 << n; return w > 8 ? number(at + w - 8, 8).map { .number(Double($0)) } : number(at, w).map { .number(Double($0)) }
        case 2, 3: guard let v = number(at, 1 << n) else { return nil }; return .number(n == 2 ? Double(Float(bitPattern: UInt32(truncatingIfNeeded: v))) : Double(bitPattern: UInt64(bitPattern: Int64(v))))
        case 4: return piece(n).map { .data(Data($0)) }
        case 5: return piece(n).map { .text(String(decoding: $0, as: UTF8.self)) }
        case 6: return n <= bytes.count / 2 ? piece(n * 2).map { p in .text(String(decoding: stride(from: p.startIndex, to: p.endIndex, by: 2).map { UInt16(p[$0]) << 8 | UInt16(p[$0 + 1]) }, as: UTF16.self)) } : nil
        case 8: return number(at, n + 1).map { .link($0) }
        case 10, 12: return refs(at, n).map { .array($0) }
        case 13:
            guard let k = refs(at, n), let v = refs(at + n * refSize, n) else { return nil }
            var m: [String: Int] = [:]
            // Only texts are looked up: in a damaged file the keys may be dictionaries that lead back here.
            for (a, b) in zip(k, v) { if isText(a), case .text(let s)? = object(a) { m[s] = b } }
            return .map(m)
        default: return Value.none
        }
    }
}
