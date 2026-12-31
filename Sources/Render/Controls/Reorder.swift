import SwiftUI
import UniformTypeIdentifiers

/// Where something lands when it is dropped on an item of a list.
public enum DropPlace: Equatable, Sendable {
    case before, after, inside
    /// The half of the item under the pointer decides: the upper or the lower one, or in a grid the left or the right one.
    public init(at p: CGPoint, in size: CGSize, sideways: Bool = false) { self = (sideways ? p.x > size.width / 2 : p.y > size.height / 2) ? .after : .before }
    /// What will follow the dropped item, nil when it comes last. `ids` is the list as it is shown.
    public func follower<ID: Equatable>(of id: ID, in ids: [ID]) -> ID? {
        guard self == .after, let i = ids.firstIndex(of: id) else { return id }
        return i + 1 < ids.count ? ids[i + 1] : nil
    }
}
/// What is dragged inside a list or from one to another.
@MainActor public enum Reorder {
    static let type = UTType(exportedAs: "app.amvon.order")
    public private(set) static var dragged: (kind: String, id: String)?
    public static func provider(_ kind: String, _ id: String) -> NSItemProvider {
        dragged = (kind, id)
        let p = NSItemProvider(); p.carry(type.identifier) { Data(id.utf8) }; return p
    }
    public static func id(_ info: DropInfo, _ kind: String) -> String? { info.hasItemsConforming(to: [type]) && dragged?.kind == kind ? dragged?.id : nil }
}
public extension NSItemProvider {
    /// Something that only this app understands. macOS offers a drag to a view by the types it knows, and it knows none of ours: the plain type beside it opens the door.
    func carry(_ type: String, _ data: @escaping @Sendable () -> Data?) {
        for t in [type, UTType.data.identifier] { registerDataRepresentation(forTypeIdentifier: t, visibility: .ownProcess) { done in done(data(), nil); return nil } }
    }
}
public extension View {
    /// Lets an item be dragged to another place in its list. A line shows where it lands; `move` gets what will follow it, nil for the end. `ids` is the list as it is shown, `gap` the space between its items.
    func reorderable(_ kind: String, _ id: String, among ids: [String], sideways: Bool = false, gap: Double = 2, move: @escaping (_ id: String, _ before: String?) -> Void) -> some View {
        onDrag { Reorder.provider(kind, id) }.dropPlace(sideways: sideways, gap: gap) { info, at in Reorder.id(info, kind) == nil ? nil : at } drop: { info, at in
            guard let from = Reorder.id(info, kind) else { return false }
            move(from, at.follower(of: id, in: ids)); return true
        }
    }
    /// Takes an item of such a list, for example into a group.
    func takesDragged(_ kind: String, _ drop: @escaping (_ id: String) -> Void) -> some View {
        dropPlace(gap: 1) { info, _ in Reorder.id(info, kind) == nil ? nil : .inside } drop: { info, _ in guard let id = Reorder.id(info, kind) else { return false }; drop(id); return true }
    }
    /// The drop itself, for lists that take other things too. Without a `gap` it stands for a whole list, not for an item in it. `place` says where what hangs on the pointer would land, nil when it does not belong here; the line or the frame follows it.
    func dropPlace(_ types: [UTType] = [], sideways: Bool = false, gap: Double = 0, copies: @escaping (DropInfo) -> Bool = { _ in false }, place: @escaping (DropInfo, DropPlace) -> DropPlace?, drop: @escaping (DropInfo, DropPlace) -> Bool) -> some View {
        modifier(DropPlaceModifier(types: types + [Reorder.type], sideways: sideways, gap: gap, copies: copies, place: place, drop: drop))
    }
}
private struct DropPlaceModifier: ViewModifier {
    let types: [UTType], sideways: Bool, gap: Double, copies: (DropInfo) -> Bool, place: (DropInfo, DropPlace) -> DropPlace?, drop: (DropInfo, DropPlace) -> Bool
    @State private var shown: DropPlace?
    func body(content: Content) -> some View {
        area(content)
            .overlay { if shown == .inside { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(DS.line3).allowsHitTesting(false) } }
            .overlay(alignment: sideways ? shown == .after ? .trailing : .leading : shown == .after ? .bottom : .top) {
                if let shown, shown != .inside {
                    let off = (gap / 2 + 1) * (shown == .after ? 1 : -1)
                    Capsule().fill(DS.ink).frame(width: sideways ? 2 : nil, height: sideways ? nil : 2).offset(x: sideways ? off : 0, y: sideways ? 0 : off).allowsHitTesting(false)
                }
            }
    }
    /// Items take drops up to the middle of the gaps around them, so that nothing falls through between two of them. A whole list has no gap.
    @ViewBuilder private func area(_ content: Content) -> some View {
        if gap > 0 { content.background { GeometryReader { g in Color.clear.contentShape(.rect).onDrop(of: types, delegate: Delegate(m: self, size: g.size)) }.padding(-gap / 2) } }
        else { content.onDrop(of: types, delegate: Delegate(m: self, size: .zero)) }
    }
    private struct Delegate: DropDelegate {
        let m: DropPlaceModifier, size: CGSize
        private func at(_ info: DropInfo) -> DropPlace? { m.place(info, DropPlace(at: info.location, in: size, sideways: m.sideways)) }
        private func show(_ p: DropPlace?) { if m.shown != p { m.shown = p } }
        func validateDrop(info: DropInfo) -> Bool { at(info) != nil }
        func dropEntered(info: DropInfo) { show(at(info)) }
        func dropExited(info: DropInfo) { show(nil) }
        func dropUpdated(info: DropInfo) -> DropProposal? { let p = at(info); show(p); return DropProposal(operation: p == nil ? .forbidden : m.copies(info) ? .copy : .move) }
        func performDrop(info: DropInfo) -> Bool { let p = at(info); show(nil); return p.map { m.drop(info, $0) } ?? false }
    }
}
