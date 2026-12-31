import Foundation
import Core

/// Which cues are chosen: one with a click, more with ⌘, all up to another one with ⇧, by mouse or with the arrow keys.
struct CueChoice: Equatable {
    private(set) var ids: Set<UUID> = []
    /// Where a range began, and where it is now.
    private var anchor: UUID?, head: UUID?
    func contains(_ id: UUID) -> Bool { ids.contains(id) }
    var isEmpty: Bool { ids.isEmpty }
    var count: Int { ids.count }
    /// The one a list scrolls to.
    var shown: UUID? { head }

    mutating func clear() { self = CueChoice() }
    mutating func choose(_ id: UUID) { ids = [id]; anchor = id; head = id }
    mutating func toggle(_ id: UUID) { if ids.remove(id) == nil { ids.insert(id) }; anchor = id; head = id }
    /// Everything between the first one chosen and this one.
    mutating func extend(to id: UUID, in all: [UUID]) {
        guard let from = anchor.flatMap(all.firstIndex(of:)), let to = all.firstIndex(of: id) else { return choose(id) }
        ids = Set(all[min(from, to)...max(from, to)]); head = id
    }
    mutating func chooseAll(_ all: [UUID]) { ids = Set(all); anchor = all.first; head = all.last }
    /// The arrow keys. With nothing chosen they begin at the end they come from.
    mutating func step(_ d: Int, extends: Bool, in all: [UUID]) {
        guard let next = all.step(from: head.flatMap { all.contains($0) ? $0 : nil }, by: d) else { return }
        if extends { extend(to: next, in: all) } else { choose(next) }
    }
}
