import AppKit
import Combine
@testable import Core
@testable import Screens

@MainActor final class FakeDisplays: DisplaySource {
    var displays: [DisplayInfo] { didSet { changed.send() } }
    let changed = PassthroughSubject<Void, Never>()
    init(_ d: [DisplayInfo]) { displays = d }
}
/// Remembers what would have been on the screens, so no test ever opens a window there.
@MainActor final class FakePresenter: OutputPresenter {
    final class Window: OutputPresenting {
        var item: OutputPlan.Item, pattern: TestPattern?, isOpen = true, updates = 0; let userClose: () -> Void, key: (NSEvent) -> Bool
        init(_ i: OutputPlan.Item, _ c: @escaping () -> Void, _ k: @escaping (NSEvent) -> Bool) { item = i; userClose = c; key = k }
        func update(_ i: OutputPlan.Item) { if i != item { updates += 1 }; item = i }
        func show(_ p: TestPattern?) { pattern = p }
        func close() { isOpen = false }
    }
    var windows: [Window] = []
    var open: [Window] { windows.filter(\.isOpen) }
    func present(_ item: OutputPlan.Item, context: AppContext, closed: @escaping () -> Void, key: @escaping (NSEvent) -> Bool) -> any OutputPresenting { let w = Window(item, closed, key); windows.append(w); return w }
}
