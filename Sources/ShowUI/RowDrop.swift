import AppKit
import Core
import Render
import SwiftUI
import UniformTypeIdentifiers

/// Where something dragged would land: in the gap before or after a row or slide, or on it.
enum DropMark: Equatable {
    case before(String), after(String), onto(String)
    var row: String { switch self { case .before(let r), .after(let r), .onto(let r): r } }
    /// Before the middle of a row or after it.
    static func gap(_ row: String, at place: Double, of length: Double) -> DropMark { place < length / 2 ? .before(row) : .after(row) }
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

/// Takes drops on a row of a list. `aim` tells where a drop at this height would go, or nil when nothing there is meant.
struct RowDrop: DropDelegate {
    let row: String, height: Double, types: [UTType]
    @Binding var mark: DropMark?
    let aim: (DropInfo, DropMark) -> DropMark?
    let drop: (DropInfo, DropMark) -> Bool
    private func place(_ i: DropInfo) -> DropMark? { aim(i, .gap(row, at: i.location.y, of: height)) }
    func validateDrop(info: DropInfo) -> Bool { info.hasItemsConforming(to: types) && place(info) != nil }
    func dropEntered(info: DropInfo) { mark = place(info) }
    func dropUpdated(info: DropInfo) -> DropProposal? {
        let m = place(info); if mark != m { mark = m }
        return DropProposal(operation: m == nil ? .forbidden : info.hasItemsConforming(to: [DropTypes.row]) && !NSEvent.modifierFlags.contains(.option) ? .move : .copy)
    }
    func dropExited(info: DropInfo) { let mark = $mark, row = row; DispatchQueue.main.async { if mark.wrappedValue?.row == row { mark.wrappedValue = nil } } }
    func performDrop(info: DropInfo) -> Bool { let m = place(info); mark = nil; return m.map { drop(info, $0) } ?? false }
}
extension View {
    /// Makes a row of a list take drops and show where they go. The area reaches over the gaps to its neighbours, so that no height between two rows is lost.
    func rowDrop(_ row: String, of types: [UTType], mark: Binding<DropMark?>, gap: Double = 2, aim: @escaping (DropInfo, DropMark) -> DropMark?, drop: @escaping (DropInfo, DropMark) -> Bool) -> some View {
        background { GeometryReader { g in Color.clear.contentShape(.rect).onDrop(of: types, delegate: RowDrop(row: row, height: g.size.height, types: types, mark: mark, aim: aim, drop: drop)) }.padding(.vertical, -gap / 2) }
            .overlay(alignment: mark.wrappedValue == .after(row) ? .bottom : .top) {
                if mark.wrappedValue == .before(row) || mark.wrappedValue == .after(row) { DropLine(vertical: false).offset(y: mark.wrappedValue == .after(row) ? 2 : -2).allowsHitTesting(false) }
            }
            .overlay { if mark.wrappedValue == .onto(row) { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(DS.line3).allowsHitTesting(false) } }
    }
}
/// The line in the gap where a drop goes.
struct DropLine: View {
    let vertical: Bool
    var body: some View { Capsule().fill(DS.ink).frame(width: vertical ? 3 : nil, height: vertical ? nil : 2) }
}
