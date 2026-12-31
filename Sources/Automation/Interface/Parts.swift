import SwiftUI
import Core
import Render


/// What something is doing right now, in one line.
struct StateLine: View {
    enum Tone { case off, busy, good, problem }
    let text: String, tone: Tone
    init(_ text: String, _ tone: Tone) { self.text = text; self.tone = tone }
    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: DS.Space.m) {
            Circle().fill(tone == .good ? DS.good : tone == .problem ? DS.bad : tone == .busy ? DS.warn : DS.ink4).frame(width: 7, height: 7).alignmentGuide(.firstTextBaseline) { $0[.bottom] + 1 }
            Text(text).font(DS.small).foregroundStyle(tone == .problem ? DS.bad : DS.ink2).fixedSize(horizontal: false, vertical: true)
        }
    }
}
/// Quiet second line under a setting.
struct Hint: View {
    let text: String
    init(_ text: String) { self.text = text }
    var body: some View { Text(text).font(DS.caption).foregroundStyle(DS.ink3).fixedSize(horizontal: false, vertical: true) }
}
/// Settings that belong together: a caption and space, no box.
struct Block<C: View>: View {
    let title: String, content: C
    init(_ title: String, @ViewBuilder content: () -> C) { self.title = title; self.content = content() }
    var body: some View { VStack(alignment: .leading, spacing: DS.Space.s) { SectionLabel(title); content }.frame(maxWidth: .infinity, alignment: .leading).padding(.bottom, DS.Space.m) }
}
struct CopyButton: View {
    let text: String, what: String
    var body: some View { IconButton("doc.on.doc", "Copy \(what)", size: 26) { NSPasteboard.general.clearContents(); NSPasteboard.general.setString(text, forType: .string) } }
}

/// Placeholder of a field, weaker than anything typed.
func placeholder(_ s: String) -> Text { Text(s).foregroundStyle(DS.ink4) }

extension View {
    /// Arrow keys move through a list, Delete removes what is chosen.
    func listKeys(step: @escaping (Int) -> Void, delete: @escaping () -> Void) -> some View { modifier(ListKeys(step: step, delete: delete)) }
    /// Fonts and ink for content shown outside a window's panel, such as popovers.
    func dsText() -> some View { font(DS.body).foregroundStyle(DS.ink).tint(.white).toggleStyle(.ds) }
}
private struct ListKeys: ViewModifier {
    let step: (Int) -> Void, delete: () -> Void
    @FocusState private var focused: Bool
    func body(content: Content) -> some View {
        content.focusable().focusEffectDisabled().focused($focused).simultaneousGesture(TapGesture().onEnded { focused = true })
            .onKeyPress(.upArrow) { step(-1); return .handled }.onKeyPress(.downArrow) { step(1); return .handled }
            .onDeleteCommand(perform: delete)
    }
}

/// A port of this Mac. Only a number that can be used is taken over.
struct PortField: View {
    @Binding var port: UInt16
    var body: some View { ValueField("Port", $port, help: "A number from 1024 to 65535", width: 76, text: { String($0) }, parse: { UInt16($0.trimmingCharacters(in: .whitespaces)).flatMap { $0 >= 1024 ? $0 : nil } }) }
}
/// A whole number of a MIDI message. `offset`: what is added to show it, for programs, which people count from one.
struct NumberBox: View {
    let label: String; @Binding var value: Int; let range: ClosedRange<Int>; var offset = 0
    var body: some View { NumberField(label, Binding { Double(value + offset) } set: { value = Int($0) - offset }, in: Double(range.lowerBound + offset)...Double(range.upperBound + offset), width: 72) }
}
