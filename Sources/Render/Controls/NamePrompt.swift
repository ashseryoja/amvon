import SwiftUI

/// Asks for a name in a popover. Return, the button and a click anywhere else take over what was typed; Escape and Cancel do not.
public struct NamePrompt: View {
    let title: String, old: String, prompt: String, action: String, done: (String) -> Void
    @State private var text: String
    @State private var isOver = false
    @FocusState private var focused: Bool
    @Environment(\.dismiss) private var dismiss
    /// `name`: what is changed; empty for something new, which is made only when it has a name.
    public init(_ title: String, name: String = "", prompt: String = "Name", action: String = "Save", done: @escaping (String) -> Void) {
        self.title = title; old = name; self.prompt = prompt; self.action = action; self.done = done; _text = State(initialValue: name)
    }
    /// The name to take over when the question goes away unanswered: only one that was typed.
    static func kept(_ text: String, instead old: String) -> String? { let t = clean(text); return t.isEmpty || t == old ? nil : t }
    static func clean(_ s: String) -> String { s.trimmingCharacters(in: .whitespacesAndNewlines) }
    private func finish() { let n = Self.clean(text); guard !n.isEmpty, !isOver else { return }; isOver = true; if n != old { done(n) }; dismiss() }
    private func cancel() { isOver = true; dismiss() }
    public var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.l) {
            Text(title).font(DS.strong)
            TextField(prompt, text: $text).dsField().focused($focused).frame(width: 220).onSubmit(finish).onExitCommand(perform: cancel).accessibilityLabel(title)
            HStack { Spacer(); Button("Cancel", action: cancel).buttonStyle(.ds()).keyboardShortcut(.cancelAction); Button(action, action: finish).buttonStyle(.ds(.primary)).keyboardShortcut(.defaultAction).disabled(Self.clean(text).isEmpty) }
        }.padding(DS.Space.xl).background(DS.panel).foregroundStyle(DS.ink)
            .onAppear { focused = true }.onDisappear { if !isOver, let n = Self.kept(text, instead: old) { isOver = true; done(n) } }
    }
}
