import SwiftUI

/// Where a list is searched: a glass, what is typed, and a cross to empty it. The same in every panel and window.
/// Escape empties it and gives the keys back to the slides, ↑ ↓ and Return go to the list that is searched.
public struct SearchField: View {
    public enum Look { case field, pill }
    @Binding var text: String
    let prompt: String, look: Look, typesAtOnce: Bool, move: ((Int) -> Void)?, submit: (() -> Void)?, leave: (() -> Void)?
    @FocusState private var focused: Bool
    @Environment(\.dismiss) private var dismiss
    /// `typesAtOnce`: it appears because somebody wants to search. `leave` runs after Escape; without it such a field stands in a popover, which the second Escape closes.
    public init(_ prompt: String = "Search", text: Binding<String>, look: Look = .field, typesAtOnce: Bool = false, move: ((Int) -> Void)? = nil, submit: (() -> Void)? = nil, leave: (() -> Void)? = nil) {
        self.prompt = prompt; _text = text; self.look = look; self.typesAtOnce = typesAtOnce; self.move = move; self.submit = submit; self.leave = leave
    }
    public var body: some View {
        HStack(spacing: DS.Space.s) {
            Image(systemName: "magnifyingglass").font(DS.caption).foregroundStyle(focused ? DS.ink : DS.ink3)
            TextField(prompt, text: $text).textFieldStyle(.plain).font(look == .pill ? DS.small : DS.body).foregroundStyle(DS.ink).focused($focused).accessibilityLabel(prompt)
                .onSubmit { submit?() }.onExitCommand(perform: escape)
                .onKeyPress(.downArrow) { arrow(1) }.onKeyPress(.upArrow) { arrow(-1) }
            if !text.isEmpty { Button { text = "" } label: { Image(systemName: "xmark.circle.fill").font(DS.small).foregroundStyle(DS.ink3).frame(width: 28, height: 28).contentShape(.rect) }.buttonStyle(.plain).help("Clear search").accessibilityLabel("Clear search").padding(.trailing, -DS.Space.m) }
        }.padding(.horizontal, DS.Space.m).frame(height: look == .pill ? 28 : DS.Height.control)
            .background(DS.well, in: shape).overlay { shape.strokeBorder(focused ? DS.line3 : DS.line).allowsHitTesting(false) }
            .contentShape(.rect).onTapGesture { focused = true }
            .onAppear { if typesAtOnce { DispatchQueue.main.async { focused = true } } }
    }
    /// A round end drawn with smooth corners would leave small ticks beside it.
    private var shape: RoundedRectangle { look == .pill ? .init(cornerRadius: 14, style: .circular) : .init(cornerRadius: DS.Radius.s, style: .continuous) }
    private func arrow(_ d: Int) -> KeyPress.Result { guard let move else { return .ignored }; move(d); return .handled }
    private func escape() {
        if typesAtOnce, leave == nil { if text.isEmpty { dismiss() } else { text = "" }; return }
        text = ""; focused = false; ListKeys.giveBack(); leave?()
    }
}
