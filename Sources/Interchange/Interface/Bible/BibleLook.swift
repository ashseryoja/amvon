import Combine
import Core
import Foundation
import ProFormat
import Render
import SwiftUI

/// The look verses wear on the screens. A change is on the screens at once, and in the settings a moment later.
@MainActor final class BibleLook: ObservableObject {
    typealias Part = ScriptureLook.Part
    /// The look, also while the style of the screen is used instead.
    @Published private(set) var slide: ProSlide?
    @Published private(set) var isOwn: Bool
    @Published var part = Part.verse
    /// The verse the look is tried on.
    enum Trial: CaseIterable { case chosen, shortest, longest
        var title: String { switch self { case .chosen: "Chosen verse"; case .shortest: "Shortest"; case .longest: "Longest" } } }
    @Published var trial = Trial.chosen
    /// The window has an undo of its own, so that nothing behind it changes.
    let undo = UndoHub()
    private struct State: Equatable { var slide: ProSlide?, isOwn: Bool }
    private unowned let bible: BibleModel // both live as long as the app
    private var saving: Task<Void, Never>?, watch: AnyCancellable?

    init(_ b: BibleModel) {
        bible = b
        let o = b.model.options.scripture, s = o.look.flatMap { try? WireMessage(data: $0) }.map(ProSlide.init(raw:))
        slide = s; isOwn = o.usesLook == true && s != nil
        publish()
        watch = b.model.context.willSave.sink { [weak self] in if self?.saving != nil { self?.store() } }
    }
    /// What verses wear now. Nil: the style of the screen.
    var used: ProSlide? { isOwn ? slide : nil }
    var size: ProSize { bible.model.ws.screens.items.first { !$0.isStage }?.size ?? ProSize(1920, 1080) }
    private var standard: ProSlide { ScriptureLook.standard(on: size, like: bible.model.ws.themeSlide(bible.model.lookTheme)) }
    private func publish() { let l = used; if bible.model.context.live.scriptureLook != l { bible.model.context.live.scriptureLook = l } }
    private func store() { saving?.cancel(); saving = nil; var o = bible.options; o.look = slide?.raw.encoded(); o.usesLook = isOwn; if o != bible.options { bible.options = o } }

    // MARK: Changing
    /// `key`: for what is dragged or typed, so that it is one step to take back.
    private func change(_ name: String, as key: String? = nil, to s: State) { undo.change(name, as: key, from: State(slide: slide, isOwn: isOwn), to: s) { [weak self] in self?.put($0) } }
    private func put(_ s: State) {
        let switched = isOwn != s.isOwn; slide = s.slide; isOwn = s.isOwn; publish()
        if switched { store(); bible.renew(); return }
        saving?.cancel()
        saving = Task { [weak self] in try? await Task.sleep(for: .milliseconds(400)); if !Task.isCancelled { self?.store(); self?.bible.refit() } }
    }
    func use(_ own: Bool) { change("Look", to: State(slide: own ? slide ?? standard : slide, isOwn: own)) }
    /// `goesOn`: more of the same may follow at once, as while something is dragged.
    func change(_ s: ProSlide, _ name: String = "Look", goesOn: Bool = false) { change(name, as: goesOn ? name : nil, to: State(slide: s, isOwn: isOwn)) }
    func edit(_ p: Part, _ name: String = "Style", goesOn: Bool = false, _ f: (inout ProElement) -> Void) { if let s = edited(p, f) { change(name, as: goesOn ? "\(p) \(name)" : nil, to: State(slide: s, isOwn: isOwn)) } }
    private func edited(_ p: Part, in s: ProSlide? = nil, _ f: (inout ProElement) -> Void) -> ProSlide? { guard var s = s ?? slide, let i = ScriptureLook.index(p, in: s) else { return s ?? slide }; f(&s.elements[i]); return s }
    func element(_ p: Part) -> ProElement? { slide.flatMap { s in ScriptureLook.index(p, in: s).map { s.elements[$0] } } }
    func arrange(_ p: ScriptureLook.Place) {
        guard let slide else { return }
        let f = p.frames(slide.size), old = element(.reference)?.frame.height ?? 0
        let s = edited(.reference, in: edited(.verse) { $0.frame = f.verse }) { e in
            e.frame = f.reference; if old > 0, f.reference.height < ScriptureLook.style(e).size * 1.2 { ScriptureLook.setFont(&e, size: (f.reference.height * 0.7).rounded()) }
        }
        if let s { change(s, "Place") }
    }
    func startOver() {
        let s = standard; guard s != slide else { return }
        undo.step { change(s, "Start over") }; bible.model.context.postUndoable("The look starts over", by: undo)
    }
    /// An option of the slides that is changed in this window, and taken back there.
    func option<T: Equatable>(_ name: String, _ k: WritableKeyPath<ScriptureOptions, T>) -> Binding<T> {
        Binding { self.bible.options[keyPath: k] } set: { new in self.undo.change(name, from: self.bible.options[keyPath: k], to: new) { [weak bible = self.bible] v in bible?.bind(k).wrappedValue = v } }
    }
    func openEditor(_ open: (String, ProSlide, @escaping (ProSlide) -> Void) -> Void) { if let s = slide { open("Bible look", s) { [weak self] n in guard let self else { return }; self.change(ScriptureLook.repaired(n, on: self.size), "Edit slide", goesOn: true) } } }
}
