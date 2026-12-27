import Combine
import Foundation

/// One part of an object that changes often, republished only when that part is different.
/// A view that watches the whole `LiveState` is laid out again on every slide, timer and second of video; most need one or two values of it.
@MainActor public final class Part<Value: Equatable>: ObservableObject {
    @Published public private(set) var value: Value
    private var bag: AnyCancellable?, isWaiting = false
    public init<O: ObservableObject>(_ object: O, _ read: @escaping @MainActor (O) -> Value) {
        value = read(object)
        // The notification comes before the change, so read on the next turn of the run loop.
        bag = object.objectWillChange.sink { [weak self, weak object] _ in
            guard let self, !self.isWaiting else { return }
            self.isWaiting = true
            DispatchQueue.main.async { MainActor.assumeIsolated {
                self.isWaiting = false
                if let object { let v = read(object); if v != self.value { self.value = v } }
            } }
        }
    }
}
