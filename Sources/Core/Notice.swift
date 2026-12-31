import Combine
import Foundation

/// One message for the operator, shown by the shell at the foot of the main window. It never moves anything else.
public struct Notice: Identifiable {
    public let id = UUID()
    public let text: String, isError: Bool, button: String?, action: (() -> Void)?
}
@MainActor public final class Notices: ObservableObject {
    @Published public var current: Notice?
    /// Goes away by itself: an error after a while, good news sooner. `button` offers the way out, such as finding a missing file.
    public func post(_ text: String, isError: Bool = true, button: String? = nil, action: (() -> Void)? = nil) {
        let n = Notice(text: text, isError: isError, button: button, action: action)
        current = n
        DispatchQueue.main.asyncAfter(deadline: .now() + (isError ? 12 : 6)) { [weak self] in if self?.current?.id == n.id { self?.current = nil } }
    }
}
