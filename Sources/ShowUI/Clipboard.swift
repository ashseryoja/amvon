import Foundation
import ProFormat
import Render

extension ProPresentation {
    /// Loose slides join the group at `spot`; complete groups come in as groups of their own behind it. Returns the new slides.
    @discardableResult mutating func paste(_ clip: SlideClip, after cue: String?) -> [String] {
        var made: [String] = [], loose: [ProCue] = [], whole: [(ProGroup, [ProCue])] = []
        for part in clip.parts {
            let cues = part.cues.compactMap { try? WireMessage(data: $0) }.map { ProCue(raw: $0).copy() }
            if part.isWholeGroup || groups.isEmpty, let g = try? WireMessage(data: part.group) { whole.append((ProGroup(raw: g), cues)) } else { loose += cues }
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
