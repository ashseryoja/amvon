import SwiftUI

/// The row that Return takes while something is being typed into a search field: the first one, until ↑ or ↓ moves it.
/// It holds on to its row by name, so it stays there when the list changes, and starts from the top when the row is gone.
public struct ListCursor<Row: Hashable>: Equatable {
    private var chosen: Row?
    public init() {}
    public func row(in rows: [Row]) -> Row? { chosen.flatMap { rows.contains($0) ? $0 : nil } ?? rows.first }
    public mutating func move(_ d: Int, in rows: [Row]) {
        guard let now = row(in: rows), let i = rows.firstIndex(of: now) else { return }
        chosen = rows[min(max(i + d, 0), rows.count - 1)]
    }
    public mutating func reset() { chosen = nil }
}
public extension View {
    /// ↑ and ↓ in a text field move the cursor of the list below it, while the caret stays in the text.
    func moves<Row: Hashable>(_ cursor: Binding<ListCursor<Row>>, in rows: [Row]) -> some View {
        onKeyPress(keys: [.upArrow, .downArrow]) { k in
            guard !rows.isEmpty else { return .ignored }
            cursor.wrappedValue.move(k.key == .upArrow ? -1 : 1, in: rows); return .handled
        }
    }
}
