import Foundation
import Core
import ProFormat

// Changes to the running order of a presentation. Pure functions on the file model, so they can be undone and tested.

/// Where slides go: into a group, before the slide now at `index`.
struct Spot: Equatable { var groupID: String; var index: Int }

extension String {
    /// Identifiers are compared without case: programs disagree about it.
    var key: String { uppercased() }
}

extension ProPresentation {
    func groupIndex(_ id: String) -> Int? { groups.firstIndex { $0.id.key == id.key } }
    func group(ofCue id: String) -> ProGroup? { groups.first { $0.cueIDs.contains { $0.key == id.key } } }
    func arrangement(_ id: String?) -> ProArrangement? { id.flatMap { i in arrangements.first { $0.id.key == i.key } } }
    /// Groups in the order they are shown, repeats included. Flattened it equals `sequence(arrangement:)`.
    func runningGroups(arrangement: String?) -> [ProGroup] {
        let byID = Dictionary(groups.map { ($0.id.key, $0) }, uniquingKeysWith: { a, _ in a })
        return self.arrangement(arrangement ?? selectedArrangementID).map { $0.groupIDs.compactMap { byID[$0.key] } } ?? groups
    }
    /// Cue identifiers in group order, each once.
    func ordered(_ ids: Set<String>) -> [String] {
        let wanted = Set(ids.map(\.key))
        return groups.flatMap(\.cueIDs).filter { wanted.contains($0.key) }
    }

    mutating func change(_ ids: Set<String>, _ f: (inout ProCue) -> Void) {
        let wanted = Set(ids.map(\.key))
        for i in cues.indices where wanted.contains(cues[i].id.key) { f(&cues[i]) }
    }
    /// Groups that lost their last slide disappear, from arrangements too. Groups that were empty before stay.
    private mutating func dropEmptied(since before: [ProGroup], keeping kept: String? = nil) {
        let had = Set(before.filter { !$0.cueIDs.isEmpty }.map(\.id.key))
        let gone = Set(groups.filter { $0.cueIDs.isEmpty && had.contains($0.id.key) && $0.id.key != kept?.key }.map(\.id.key))
        guard !gone.isEmpty else { return }
        groups.removeAll { gone.contains($0.id.key) }
        replaceInArrangements(Dictionary(uniqueKeysWithValues: gone.map { ($0, []) }))
    }
    private mutating func replaceInArrangements(_ map: [String: [String]]) {
        for i in arrangements.indices {
            let old = arrangements[i].groupIDs; var new: [String] = []
            // A group merged into its neighbour must not make that neighbour play twice in a row.
            for id in old { if let parts = map[id.key] { for p in parts where new.last?.key != p.key { new.append(p) } } else { new.append(id) } }
            if new != old { arrangements[i].groupIDs = new }
        }
    }

    // MARK: Slides
    mutating func moveSlides(_ ids: [String], to spot: Spot) {
        guard let g = groupIndex(spot.groupID), !ids.isEmpty else { return }
        let before = groups, moving = Set(ids.map(\.key)), target = groups[g].cueIDs
        let index = min(max(spot.index, 0), target.count)
        let at = index - target.prefix(index).filter { moving.contains($0.key) }.count
        for i in groups.indices where groups[i].cueIDs.contains(where: { moving.contains($0.key) }) { groups[i].cueIDs.removeAll { moving.contains($0.key) } }
        groups[g].cueIDs.insert(contentsOf: ids, at: at)
        dropEmptied(since: before, keeping: spot.groupID)
    }
    mutating func insertSlides(_ new: [ProCue], at spot: Spot) {
        guard let g = groupIndex(spot.groupID) else { return }
        cues.append(contentsOf: new)
        groups[g].cueIDs.insert(contentsOf: new.map(\.id), at: min(max(spot.index, 0), groups[g].cueIDs.count))
    }
    mutating func deleteSlides(_ ids: Set<String>) {
        let gone = Set(ids.map(\.key)), before = groups
        for i in groups.indices where groups[i].cueIDs.contains(where: { gone.contains($0.key) }) { groups[i].cueIDs.removeAll { gone.contains($0.key) } }
        cues.removeAll { gone.contains($0.id.key) }
        dropEmptied(since: before)
    }
    /// Copies stand together behind the last selected slide of each group. Returns their identifiers.
    @discardableResult mutating func duplicateSlides(_ ids: Set<String>) -> [String] {
        let wanted = Set(ids.map(\.key)); var made: [String] = []
        for i in groups.indices {
            let list = groups[i].cueIDs
            guard let last = list.lastIndex(where: { wanted.contains($0.key) }) else { continue }
            let copies = list.filter { wanted.contains($0.key) }.compactMap { cue($0)?.copy() }
            cues.append(contentsOf: copies); made += copies.map(\.id)
            groups[i].cueIDs.insert(contentsOf: copies.map(\.id), at: last + 1)
        }
        return made
    }
    /// The place right behind a slide, or the end of the presentation. Makes a group when there is none.
    mutating func spot(after cue: String?) -> Spot {
        if let cue, let g = group(ofCue: cue), let i = g.cueIDs.firstIndex(where: { $0.key == cue.key }) { return Spot(groupID: g.id, index: i + 1) }
        if groups.isEmpty { groups = [ProGroup(name: "Verse 1", color: ProColor(0.13, 0.55, 0.60))] }
        return Spot(groupID: groups.last!.id, index: groups.last!.cueIDs.count)
    }

    // MARK: Groups
    /// Puts slides into a group called `kind.name`. What surrounds them keeps its group; a group cut in two keeps playing in full in every arrangement.
    mutating func assign(_ ids: Set<String>, to kind: NamedColor) {
        let wanted = Set(ids.map(\.key)); var out: [ProGroup] = [], map: [String: [String]] = [:]
        for g in groups {
            let list = g.cueIDs
            guard list.contains(where: { wanted.contains($0.key) }) else { out.append(g); continue }
            var runs: [(on: Bool, ids: [String])] = []
            for id in list { let on = wanted.contains(id.key); if runs.last?.on == on { runs[runs.count - 1].ids.append(id) } else { runs.append((on, [id])) } }
            var parts: [String] = [], identityUsed = false
            for run in runs {
                if run.on {
                    if let last = out.last, last.name == kind.name { out[out.count - 1].cueIDs += run.ids; if !parts.contains(last.id) { parts.append(last.id) }; continue }
                    var n = runs.count == 1 ? g : ProGroup(name: kind.name, color: kind.color)
                    if runs.count == 1 { identityUsed = true }
                    n.restyle(kind); n.cueIDs = run.ids
                    out.append(n); parts.append(n.id)
                } else {
                    var n = g
                    if identityUsed { n.id = newProID() }
                    identityUsed = true
                    n.cueIDs = run.ids; out.append(n); parts.append(n.id)
                }
            }
            if parts != [g.id] { map[g.id.key] = parts }
        }
        groups = out
        replaceInArrangements(map)
    }
    mutating func changeGroup(_ id: String, _ f: (inout ProGroup) -> Void) { if let i = groupIndex(id) { f(&groups[i]) } }
    mutating func deleteGroup(_ id: String) {
        guard let i = groupIndex(id) else { return }
        let ids = Set(groups[i].cueIDs.map(\.key))
        groups.remove(at: i); cues.removeAll { ids.contains($0.id.key) }
        replaceInArrangements([id.key: []])
    }
    /// The copy has slides of its own and follows the original.
    @discardableResult mutating func duplicateGroup(_ id: String) -> [String] {
        guard let i = groupIndex(id) else { return [] }
        let copies = groups[i].cueIDs.compactMap { cue($0)?.copy() }
        var g = groups[i]; g.id = newProID(); g.cueIDs = copies.map(\.id)
        cues.append(contentsOf: copies); groups.insert(g, at: i + 1)
        return g.cueIDs
    }
    /// Moves whole groups in group order so that they stand before the group now at `index`.
    mutating func moveGroups(_ ids: [String], to index: Int) {
        let keys = Set(ids.map(\.key)), at = index - groups.prefix(index).filter { keys.contains($0.id.key) }.count
        let moving = ids.compactMap { id in groups.first { $0.id.key == id.key } }
        groups.removeAll { keys.contains($0.id.key) }
        groups.insert(contentsOf: moving, at: min(max(at, 0), groups.count))
    }

    // MARK: Arrangements
    @discardableResult mutating func addArrangement(_ name: String, groupIDs: [String]? = nil) -> String {
        let a = ProArrangement(name: name, groupIDs: groupIDs ?? groups.map(\.id)); arrangements.append(a); return a.id
    }
    mutating func changeArrangement(_ id: String, _ f: (inout [String]) -> Void) {
        guard let i = arrangements.firstIndex(where: { $0.id.key == id.key }) else { return }
        var list = arrangements[i].groupIDs; f(&list); arrangements[i].groupIDs = list
    }
    mutating func renameArrangement(_ id: String, _ name: String) { if let i = arrangements.firstIndex(where: { $0.id.key == id.key }) { arrangements[i].name = name } }
    @discardableResult mutating func duplicateArrangement(_ id: String, name: String) -> String? {
        guard let i = arrangements.firstIndex(where: { $0.id.key == id.key }) else { return nil }
        let a = ProArrangement(name: name, groupIDs: arrangements[i].groupIDs); arrangements.insert(a, at: i + 1); return a.id
    }
    mutating func deleteArrangement(_ id: String) {
        arrangements.removeAll { $0.id.key == id.key }
        if selectedArrangementID?.key == id.key { selectedArrangementID = nil }
    }
}

extension Array {
    /// Moves elements so that they stand before the one now at `target`.
    mutating func move(_ from: IndexSet, before target: Int) {
        let moving = from.filter(indices.contains).map { self[$0] }, at = target - from.filter { $0 < target }.count
        self = enumerated().filter { !from.contains($0.offset) }.map(\.element)
        insert(contentsOf: moving, at: Swift.min(Swift.max(at, 0), count))
    }
}

extension ProGroup {
    /// Takes over name, colour and key. The link to ProPresenter's own list of groups is cut, because it would bring the old name back.
    mutating func restyle(_ k: NamedColor) {
        if name != k.name { raw.edit([1]) { g in g.edit([5]) { $0.set(1, string: newProID()) }; g.set(6, nil) } }
        name = k.name; color = k.color
        if let c = k.key.flatMap(ProKey.code) { hotKey = c } else if raw.at(1, 4)?.int(1) != nil { hotKey = nil }
    }
}

extension ProCue {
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
    /// Adds an action. Kinds that make sense once per slide replace the earlier one.
    mutating func add(_ a: ProAction) {
        var list = actions
        func same(_ b: ProAction) -> Bool {
            guard a.kind == b.kind else { return false }
            switch a.kind {
            case .look: return true
            case .media: return (a.media?.content == .audio) == (b.media?.content == .audio)
            case .stage: return Set(a.stageAssignments.map(\.screenID)) == Set(b.stageAssignments.map(\.screenID))
            case .timer, .prop, .message, .macro, .clearGroup: return a.reference?.id == b.reference?.id
            case .clear: return a.raw.message(26) == b.raw.message(26)
            default: return false
            }
        }
        if let i = list.firstIndex(where: same) { list[i] = a } else { list.append(a) }
        actions = list
    }
}
