import SwiftUI
import Core
import Render

/// Who may send OSC, and what can be sent.
struct OSCSettingsPage: View {
    @ObservedObject var model: AutomationModel
    @ObservedObject var osc: OSCService
    @State private var address = ""
    @State private var showsExamples = false
    static let examples: [(address: String, words: String)] = [
        ("/amvon/next, /amvon/previous", "Change the slide"), ("/amvon/slide 5", "Slide 5 of the presentation on air"), ("/amvon/clear, /amvon/clear/media", "Clear everything or one layer"),
        ("/amvon/macro \"Name\"", "Also look, media and audio"), ("/amvon/timer/start \"Name\"", "Also stop, reset, show and hide"), ("/amvon/prop \"Name\" 1", "1 shows, 0 hides"),
        ("/amvon/playlist \"Name\"", "Starts or stops a DJ playlist"), ("/amvon/transport/audio/toggle", "Also play, pause, seek and skip"), ("/amvon/record 1", "1 starts, 0 stops"),
    ]
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.l) {
            Block("Receive OSC") {
                Toggle("Listen to lighting desks and show controllers", isOn: $model.settings.osc.isOn).frame(minHeight: DS.Height.control)
                Field("Listen on") { Choice("Listen on", $model.settings.osc.interface, interfaceChoices(model, current: model.settings.osc.interface), look: .pill) }
                Field("Port") { PortField(port: $model.settings.osc.port) }
                switch osc.state {
                case .off: StateLine("Off", .off)
                case .on(let a, let p): StateLine("Listening on \(a), port \(String(p))", .good)
                case .failed(let s): StateLine(s, .problem)
                }
                if let l = osc.last { Hint("Last: \(l.text)") }
                if let e = model.lastOSCError { StateLine(e, .problem) }
            }
            Block("Who may send") {
                Hint("OSC has no password. Only these addresses are heard.")
                ForEach(model.settings.osc.allowed, id: \.self) { a in
                    Field(a == "127.0.0.1" ? "This Mac (127.0.0.1)" : a) { IconButton("minus.circle", "Remove \(a)") { model.settings.osc.allowed.removeAll { $0 == a } } }
                }
                if model.settings.osc.allowed.isEmpty { Text("Nobody. Add the address of a device to hear it.").foregroundStyle(DS.ink3).frame(minHeight: DS.Height.row) }
                HStack(spacing: DS.Space.m) { TextField("Address", text: $address, prompt: placeholder("Address, such as 192.168.1.20")).dsField().frame(width: 260).onSubmit(add); Button("Add", action: add).buttonStyle(.ds(.outline)).disabled(!valid) }
            }
            VStack(alignment: .leading, spacing: DS.Space.m) {
                Button { withAnimation(DS.Motion.base) { showsExamples.toggle() } } label: { HStack(spacing: DS.Space.s) { Text("What can be sent"); Image(systemName: "chevron.right").font(DS.caption).foregroundStyle(DS.ink3).rotationEffect(.degrees(showsExamples ? 90 : 0)) }.frame(minHeight: DS.Height.control).contentShape(.rect) }.buttonStyle(.plain).accessibilityValue(showsExamples ? "Open" : "Closed")
                if showsExamples { Grid(alignment: .leadingFirstTextBaseline, horizontalSpacing: DS.Space.xl, verticalSpacing: DS.Space.m) { ForEach(Self.examples, id: \.address) { e in GridRow { Text(e.address).font(DS.mono).textSelection(.enabled); Text(e.words).font(DS.small).foregroundStyle(DS.ink3) } } } }
            }
        }
    }
    private var valid: Bool { address.contains(".") && isAddress(address.trimmingCharacters(in: .whitespaces)) }
    private func add() { let a = address.trimmingCharacters(in: .whitespaces); guard valid, !model.settings.osc.allowed.contains(a) else { return }; model.settings.osc.allowed.append(a); address = "" }
}
