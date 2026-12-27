import AppKit
import Core
import ProFormat

/// Slides on the pasteboard or in a drag, with the groups they came from. Whoever has slides to give writes one, and they can be pasted into any presentation.
public struct SlideClip: Codable, Equatable {
    public struct Part: Codable, Equatable { public var group: Data, cues: [Data], isWholeGroup: Bool }
    public var parts: [Part]
    public var count: Int { parts.reduce(0) { $0 + $1.cues.count } }
    public var cues: [ProCue] { parts.flatMap(\.cues).compactMap { try? WireMessage(data: $0) }.map(ProCue.init(raw:)) }

    public init?(_ ids: Set<String>, from p: ProPresentation) {
        let wanted = Set(ids.map { $0.uppercased() })
        parts = p.groups.compactMap { g in
            let all = g.cueIDs, cues = all.filter { wanted.contains($0.uppercased()) }.compactMap { p.cue($0) }
            guard !cues.isEmpty else { return nil }
            var bare = g; bare.cueIDs = []
            // Verses keep their look wherever they go.
            return Part(group: bare.raw.encoded(), cues: cues.map { var c = $0; if p.isScripture { c.isScripture = true }; return c.raw.encoded() }, isWholeGroup: cues.count == all.count)
        }
        if parts.isEmpty { return nil }
    }
    /// Slides that belong to no presentation yet. `name`: of their group, where they need one.
    public init?(_ cues: [ProCue], name: String) {
        guard !cues.isEmpty else { return nil }
        parts = [Part(group: ProGroup(name: name, color: ProColor(0.35, 0.38, 0.43)).raw.encoded(), cues: cues.map { $0.raw.encoded() }, isWholeGroup: false)]
    }
    public static let type = NSPasteboard.PasteboardType(DragKind.slides)
    public static func isOn(_ b: NSPasteboard = .general) -> Bool { b.availableType(from: [type]) != nil }
    public static func read(_ b: NSPasteboard) -> SlideClip? { b.data(forType: type).flatMap { try? JSONDecoder().decode(SlideClip.self, from: $0) } }
    /// `words`: what other programs and text fields get. Nil: the words of the slides.
    public func write(to b: NSPasteboard, words: String? = nil) {
        b.clearContents()
        if let d = try? JSONEncoder().encode(self) { b.setData(d, forType: Self.type) }
        b.setString(words ?? text, forType: .string)
    }
    /// The words alone, for pasting into other programs.
    public var text: String {
        cues.compactMap(\.slide).map { $0.elements.map(RichText.plain).filter { !$0.isEmpty }.joined(separator: "\n") }.filter { !$0.isEmpty }.joined(separator: "\n\n")
    }
}

public extension ProCue {
    /// The same slide with identifiers of its own. References inside the slide, such as the order of builds, follow; those to macros, looks and other outside things stay.
    func copy() -> ProCue {
        var ids = [id] + actions.flatMap { [$0.id, $0.media?.id ?? ""] }
        if let s = slide { ids.append(s.id); for e in s.elements { ids.append(e.id); ids += [2, 3].compactMap { e.raw.at($0, 1)?.string(1) } } }
        var data = raw.encoded()
        // Every identifier is 36 characters long, so replacing the text keeps all lengths in the message right.
        for old in Set(ids) where old.utf8.count == 36 {
            let from = Data(old.utf8), to = Data(newProID().utf8); var start = data.startIndex
            while let r = data.range(of: from, in: start..<data.endIndex) { data.replaceSubrange(r, with: to); start = r.lowerBound + 36 }
        }
        return (try? WireMessage(data: data)).map(ProCue.init(raw:)) ?? self
    }
}
