import AppKit
import Core
import Render
import SwiftUI
import UniformTypeIdentifiers

/// Where something dragged would land: in the gap before or after a row or slide, or on it.
enum DropMark: Equatable {
    case before(String), after(String), onto(String)
    init(_ place: DropPlace, _ row: String) { self = switch place { case .before: .before(row); case .after: .after(row); case .inside: .onto(row) } }
    var row: String { switch self { case .before(let r), .after(let r), .onto(let r): r } }
}

/// What is dragged within the sidebar. Files travel as files; rows are only known to this window.
enum DraggedRow: Equatable {
    case playlist(UUID), entries(Set<UUID>, playlist: UUID)
    /// The provider carries no more than the fact that a row is on its way.
    var provider: NSItemProvider {
        let p = NSItemProvider(); p.suggestedName = "Playlist"
        p.registerDataRepresentation(forTypeIdentifier: DropTypes.row.identifier, visibility: .ownProcess) { $0(Data(), nil); return nil }
        return p
    }
}

extension LibraryModel {
    /// The row of the sidebar that hangs on the pointer. What comes from other lists of the window is none of it.
    func dragged(_ info: DropInfo) -> DraggedRow? { info.hasItemsConforming(to: [DropTypes.row]) ? dragged : nil }
}
extension View {
    /// Makes a row of the sidebar take drops: files are copied into it, rows move unless ⌥ is held.
    func rowDrop(_ types: [UTType], place: @escaping (DropInfo, DropPlace) -> DropPlace?, drop: @escaping (DropInfo, DropPlace) -> Bool) -> some View {
        dropPlace(types, gap: 2, copies: { !$0.hasItemsConforming(to: [DropTypes.row]) || NSEvent.modifierFlags.contains(.option) }, place: place, drop: drop)
    }
}
/// The line in the gap where a drop goes.
struct DropLine: View {
    let vertical: Bool
    var body: some View { Capsule().fill(DS.ink).frame(width: vertical ? 3 : nil, height: vertical ? nil : 2) }
}
