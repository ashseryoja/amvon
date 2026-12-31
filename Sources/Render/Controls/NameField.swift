import SwiftUI

/// The name of something. It counts when typing ends, however it ends: with Return, with a click anywhere, or because something else is shown.
/// Give the field the identity of what it names, `.id(item.id)`, so that a name never lands on the next one. An empty name is refused unless it means something.
public struct NameField: View {
    let label: String, name: String, prompt: String, allowsEmpty: Bool, width: CGFloat?, rename: (String) -> Void
    public init(_ label: String, _ name: String, prompt: String = "", allowsEmpty: Bool = false, width: CGFloat? = nil, rename: @escaping (String) -> Void) {
        self.label = label; self.name = name; self.prompt = prompt; self.allowsEmpty = allowsEmpty; self.width = width; self.rename = rename
    }
    public var body: some View {
        ValueField(label, Binding(get: { name }, set: rename), prompt: prompt, width: width, alignment: .left, letters: .words, text: { $0 }, parse: { s in
            let n = s.trimmingCharacters(in: .whitespacesAndNewlines); return n.isEmpty && !allowsEmpty ? nil : n
        })
    }
}
