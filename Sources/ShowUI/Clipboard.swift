import AppKit
import Core
import ProFormat
import Render

/// Slides on the pasteboard or in a drag, with the groups they came from.
struct SlideClip: Codable, Equatable {
    struct Part: Codable, Equatable { var group: Data; var cues: [Data]; var isWholeGroup: Bool }
    var parts: [Part]
    var count: Int { parts.reduce(0) { $0 + $1.cues.count } }

    init?(_ ids: Set<String>, from p: ProPresentation) {
        let wanted = Set(ids.map(\.key))
        parts = p.groups.compactMap { g in
            let all = g.cueIDs, cues = all.filter { wanted.contains($0.key) }.compactMap { p.cue($0) }
            guard !cues.isEmpty else { return nil }
            var bare = g; bare.cueIDs = []
            return Part(group: bare.raw.encoded(), cues: cues.map { $0.raw.encoded() }, isWholeGroup: cues.count == all.count)
        }
        if parts.isEmpty { return nil }
    }
    static let type = NSPasteboard.PasteboardType(DragKind.slides)
    static func read(_ b: NSPasteboard) -> SlideClip? { b.data(forType: type).flatMap { try? JSONDecoder().decode(SlideClip.self, from: $0) } }
    func write(to b: NSPasteboard) {
        b.clearContents()
        if let d = try? JSONEncoder().encode(self) { b.setData(d, forType: Self.type) }
        b.setString(text, forType: .string)
    }
    /// The words alone, for pasting into other programs.
    var text: String {
        parts.flatMap(\.cues).compactMap { (try? WireMessage(data: $0)).map(ProCue.init(raw:))?.slide }
            .map { $0.elements.map(RichText.plain).filter { !$0.isEmpty }.joined(separator: "\n") }.filter { !$0.isEmpty }.joined(separator: "\n\n")
    }
}

extension ProPresentation {
    /// Loose slides join the group at `spot`; complete groups come in as groups of their own behind it. Returns the new slides.
    @discardableResult mutating func paste(_ clip: SlideClip, after cue: String?) -> [String] {
        var made: [String] = [], loose: [ProCue] = [], whole: [(ProGroup, [ProCue])] = []
        for part in clip.parts {
            let cues = part.cues.compactMap { try? WireMessage(data: $0) }.map { ProCue(raw: $0).copy() }
            if part.isWholeGroup, let g = try? WireMessage(data: part.group) { whole.append((ProGroup(raw: g), cues)) } else { loose += cues }
        }
        // Into an empty presentation, everything arrives as groups.
        let anchor = cue.flatMap { group(ofCue: $0)?.id } ?? groups.last?.id
        if !loose.isEmpty { let s = spot(after: cue); insertSlides(loose, at: s); made += loose.map(\.id) }
        var at = anchor.flatMap(groupIndex).map { $0 + 1 } ?? groups.count
        for (g, cues) in whole {
            var g = g; g.id = newProID(); g.cueIDs = cues.map(\.id)
            self.cues.append(contentsOf: cues); groups.insert(g, at: at); at += 1; made += g.cueIDs
        }
        return made
    }
}
