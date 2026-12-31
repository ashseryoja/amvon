import Core
import SwiftUI

public extension View {
    /// The keys of a list in which one item is chosen: the arrows choose the next one, Delete removes it, Return opens it. Call `keys.take()` when the list is clicked.
    func listKeys<ID: Hashable>(_ keys: ListKeys, in ids: [ID], chosen: ID?, choose: @escaping (ID) -> Void, open: @escaping (ID) -> Void = { _ in }, delete: @escaping (ID) -> Void = { _ in }) -> some View {
        listKeys(keys) { k, _ in
            switch k {
            case .up: ids.step(from: chosen, by: -1).map(choose)
            case .down: ids.step(from: chosen, by: 1).map(choose)
            case .open: chosen.map(open)
            case .delete: chosen.map(delete)
            default: break
            }
        }
    }
}
