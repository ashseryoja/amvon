import AppKit

/// What is selected in a list, and from where the next click with Shift reaches.
/// It knows rows only by their names, so the slides, the libraries and the playlists share it.
struct RowSelection: Equatable {
    var ids: Set<String> = []
    private(set) var anchor: String?

    /// Just this row, or nothing.
    mutating func select(_ id: String?) { ids = id.map { [$0] } ?? []; anchor = id }
    /// Several rows; a click with Shift then reaches from `from`.
    mutating func select(_ new: Set<String>, from: String?) { ids = new; anchor = from }
    /// A plain click takes one row, Command adds or removes it, Shift reaches from the last one. True for a plain click, which also opens or shows.
    mutating func click(_ id: String, in order: [String], _ m: NSEvent.ModifierFlags) -> Bool {
        if m.contains(.command) { ids.formSymmetricDifference([id]); anchor = id; return false }
        if m.contains(.shift), let a = anchor.flatMap(order.firstIndex), let b = order.firstIndex(of: id) { ids = Set(order[min(a, b)...max(a, b)]); return false }
        select(id); return true
    }
    /// Rows that are gone, or out of sight, are not selected either.
    mutating func keep(_ there: Set<String>) {
        if !ids.isSubset(of: there) { ids.formIntersection(there) }
        if let a = anchor, !there.contains(a) { anchor = nil }
    }
    /// When nothing but `old` is selected, the selection goes along to `new`.
    mutating func follow(_ old: String?, to new: String?) { if let old, let new, old != new, ids == [old] { select(new) } }
}
