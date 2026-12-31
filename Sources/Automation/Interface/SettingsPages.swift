import SwiftUI
import CoreImage.CIFilterBuiltins
import Core
import Render

struct NetworkSettingsPage: View {
    @ObservedObject var model: AutomationModel
    @State private var shown = Role.control
    @State private var newPassword = ""
    @State private var editing: Role?
    @State private var forgetAll = false
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.l) {
            Block("Web remote") {
                Toggle("Control the show from a browser", isOn: $model.settings.network.isOn).frame(minHeight: DS.Height.control)
                Field("Listen on") { Choice("Listen on", $model.settings.network.interface, [("", "Every network")] + interfaceChoices(model, current: model.settings.network.interface), look: .pill) }
                Field("Port") { PortField(port: $model.settings.network.port) }
                status
                Hint("Traffic is not encrypted. Use a network you trust.")
            }
            if case .running = model.serverState { connect }
            Block("Access") {
                access(.control, "Remote control", "Can change everything")
                access(.view, "View only", "Slides, timers and the stage view")
            }
            devices
        }
    }
    @ViewBuilder private var status: some View {
        switch model.serverState {
        case .stopped: StateLine("Off", .off)
        case .starting: StateLine("Starting…", .busy)
        case .running: StateLine(model.sockets.isEmpty ? "On, nobody is connected" : "On, connected now: \(model.sockets.count)", .good)
        case .failed(let s): StateLine(s, .problem)
        }
    }
    private var connect: some View {
        Block("Connect a device") {
            HStack(alignment: .top, spacing: DS.Space.xl) {
                if let a = model.addresses.first { QRCode(text: a + (model.codes[shown].map { "#code=\($0)" } ?? "")).frame(width: 156, height: 156) }
                VStack(alignment: .leading, spacing: DS.Space.m) {
                    if model.settings.access.view != nil { Segments($shown, [.init(.control, "Remote control"), .init(.view, "View only")]) }
                    Text(model.codes[shown] == nil ? "Scan with a phone on the same network, then enter the code." : "Scan with a phone on the same network. The picture includes the code.").foregroundStyle(DS.ink2).fixedSize(horizontal: false, vertical: true)
                    ForEach(model.addresses, id: \.self) { a in HStack(spacing: DS.Space.xs) { Text(a).font(DS.mono).textSelection(.enabled); CopyButton(text: a, what: "address") } }
                    if let first = model.addresses.first { HStack(spacing: DS.Space.xs) { Text("Stage view: \(first)stage").font(DS.small).foregroundStyle(DS.ink3).textSelection(.enabled); CopyButton(text: first + "stage", what: "stage address") } }
                }
            }.padding(.top, DS.Space.xs)
        }
    }
    private func access(_ r: Role, _ title: String, _ note: String) -> some View {
        let secret = r == .control ? model.settings.access.control : model.settings.access.view
        return HStack(spacing: DS.Space.s) {
            VStack(alignment: .leading, spacing: 2) { Text(title); Hint(note) }
            Spacer()
            if let c = model.codes[r] { Text(c).font(DS.text(16, .medium)).monospaced().textSelection(.enabled); CopyButton(text: c, what: "code") }
            else { Text(secret == nil ? "Off" : secret!.isCode ? "Code is set" : "Password is set").font(DS.small).foregroundStyle(DS.ink3) }
            Button(secret == nil ? "Make a code" : "New code") { model.newCode(r) }.buttonStyle(.ds(.outline)).help("Shown until Amvon quits. Devices that are already paired stay connected.")
            IconMenu("ellipsis", "More for \(title.lowercased())") {
                Button("Use a password…") { newPassword = ""; editing = r }
                if r == .view, secret != nil { Button("Turn off") { model.turnOff(.view); shown = .control } }
            }.popover(isPresented: Binding(get: { editing == r }, set: { if !$0 { editing = nil } })) {
                VStack(alignment: .leading, spacing: DS.Space.l) {
                    SectionLabel("Password instead of a code")
                    SecureField("Password", text: $newPassword, prompt: placeholder("At least 8 characters")).dsField().onSubmit { save(r) }
                    HStack { Spacer(); Button("Cancel") { editing = nil }.buttonStyle(.ds()); Button("Set password") { save(r) }.buttonStyle(.ds(.primary)).keyboardShortcut(.defaultAction).disabled(newPassword.count < 8) }
                }.padding(DS.Space.xl).frame(width: 300).dsText()
            }
        }.frame(minHeight: 44)
    }
    private func save(_ r: Role) { guard newPassword.count >= 8, newPassword.utf8.count <= 200 else { return }; model.setPassword(newPassword, r); newPassword = ""; editing = nil }
    private var devices: some View {
        Block("Paired devices") {
            let list = model.settings.access.devices.sorted { $0.lastSeen > $1.lastSeen }
            if list.isEmpty { Text("None yet").foregroundStyle(DS.ink3).frame(minHeight: DS.Height.row) }
            else { Hint("A device stays paired for 30 days after its last visit.") }
            ForEach(list) { d in
                let on = model.sockets[d.id] != nil
                HStack(spacing: DS.Space.m) {
                    Circle().fill(on ? DS.good : DS.ink4).frame(width: 7, height: 7).accessibilityLabel(on ? "Connected" : "Not connected")
                    VStack(alignment: .leading, spacing: 2) { Text(d.name); Hint("\(d.role == .control ? "Remote control" : "View only"), paired \(d.created.formatted(date: .abbreviated, time: .shortened))") }
                    Spacer(); Button("Forget") { model.auth.revoke([d.id]) }.buttonStyle(.ds()).help("This device will have to enter a code again")
                }.frame(minHeight: 44)
            }
            if list.count > 1 {
                Button("Forget all devices…") { forgetAll = true }.buttonStyle(.ds(.danger)).confirmationDialog("Forget all \(list.count) devices?", isPresented: $forgetAll) { Button("Forget all", role: .destructive) { model.auth.revoke(Set(list.map(\.id))) } } message: { Text("Everyone has to enter a code again.") }
            }
        }
    }
}
/// Networks of this Mac, plus the chosen one when it is unplugged.
@MainActor private func interfaceChoices(_ m: AutomationModel, current: String) -> [(String, String)] {
    let all = m.interfaces.map { ($0.name, $0.isLocal ? "This Mac only" : "\($0.title) (\($0.address))") }
    return current.isEmpty || all.contains { $0.0 == current } ? all : all + [(current, "\(current), not connected")]
}
struct QRCode: View {
    let text: String
    var body: some View {
        if let i = Self.image(text) { Image(decorative: i, scale: 1).resizable().padding(DS.Space.m).background(.white, in: .rect(cornerRadius: DS.Radius.m)).accessibilityLabel("Code with the address of the web remote") }
    }
    static func image(_ s: String) -> CGImage? {
        let f = CIFilter.qrCodeGenerator(); f.message = Data(s.utf8); f.correctionLevel = "M"
        return (f.outputImage?.samplingNearest().transformed(by: CGAffineTransform(scaleX: 12, y: 12))).flatMap { CIContext().createCGImage($0, from: $0.extent) }
    }
}

struct MIDISettingsPage: View {
    @ObservedObject var model: AutomationModel
    @ObservedObject var midi: MIDIService
    @State private var learning: UUID?
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.l) {
            Block("Devices") {
                Toggle("Use MIDI", isOn: $model.settings.midi.isOn).frame(minHeight: DS.Height.control)
                if let e = midi.error { StateLine(e, .problem) }
                if model.settings.midi.isOn {
                    HStack(alignment: .top, spacing: DS.Space.xxl) {
                        devices("Listen to", midi.inputs.map(\.name)) { n in Binding(get: { !model.settings.midi.mutedInputs.contains(n) }, set: { if $0 { model.settings.midi.mutedInputs.remove(n) } else { model.settings.midi.mutedInputs.insert(n) } }) }
                        devices("Send to", midi.outputs.map(\.name)) { n in Binding(get: { model.settings.midi.outputs.contains(n) }, set: { if $0 { model.settings.midi.outputs.insert(n) } else { model.settings.midi.outputs.remove(n) } }) }
                    }.padding(.top, DS.Space.xs)
                    if let l = midi.lastReceived { StateLine("\(l.text), from \(l.device)", .good) }
                }
                Hint("Other programs on this Mac see a port called “Amvon”.")
            }
            Block("What notes and buttons do") {
                ForEach($model.settings.midi.mappings) { $m in
                    line($m); Hairline().padding(.vertical, DS.Space.xs)
                }
                if model.settings.midi.mappings.isEmpty { Text("Nothing is mapped yet").foregroundStyle(DS.ink3).frame(minHeight: DS.Height.row) }
                Button { model.settings.midi.mappings.append(MIDIMapping(channel: nil, kind: .note, number: 60, command: nil)) } label: { Label("Add a line", systemImage: "plus") }.buttonStyle(.ds(.outline))
            }
        }.onDisappear { if learning != nil { midi.learn = nil } }
    }
    private func devices(_ title: String, _ names: [String], _ on: @escaping (String) -> Binding<Bool>) -> some View {
        VStack(alignment: .leading, spacing: DS.Space.xs) {
            SectionLabel(title)
            ForEach(Array(names.enumerated()), id: \.offset) { _, n in Toggle(n, isOn: on(n)).lineLimit(1).frame(minHeight: DS.Height.control) }
            if names.isEmpty { Text("No devices are plugged in").font(DS.small).foregroundStyle(DS.ink3) }
        }.frame(maxWidth: .infinity, alignment: .leading)
    }
    private func line(_ m: Binding<MIDIMapping>) -> some View {
        let id = m.wrappedValue.id, kind = m.wrappedValue.kind
        return VStack(alignment: .leading, spacing: DS.Space.s) {
            HStack(spacing: DS.Space.m) {
                Switch("Use this line", m.isOn)
                Choice("Message", m.kind, [(.note, "Note"), (.control, "Control"), (.program, "Program")], look: .pill)
                NumberBox(label: "Number", value: m.number, range: 0...127, offset: kind == .program ? 1 : 0)
                if kind == .note { Text(MIDIMessage.noteName(m.wrappedValue.number)).font(DS.small).foregroundStyle(DS.ink3) }
                Choice("Channel", m.channel, [(nil, "Any channel")] + (1...16).map { (Optional($0), "Channel \($0)") }, look: .pill)
                Spacer(minLength: 0)
                Button(learning == id ? "Press a key…" : "Learn") { toggleLearn(id) }.buttonStyle(.ds(.outline)).disabled(!model.settings.midi.isOn).help(model.settings.midi.isOn ? "Take the next key or button from the device. A pedal or fader acts once when it passes the middle." : "Turn MIDI on first")
                IconButton("trash", "Delete this line") { model.settings.midi.mappings.removeAll { $0.id == id } }
            }
            HStack(spacing: DS.Space.s) {
                CommandField(context: model.context, command: m.command)
                if let d = m.wrappedValue.device { Button("Only from \(d)") { m.wrappedValue.device = nil }.buttonStyle(.ds()).help("Click to accept this from any device") }
            }
        }.opacity(m.wrappedValue.isOn ? 1 : 0.6)
    }
    private func toggleLearn(_ id: UUID) {
        guard learning != id else { learning = nil; midi.learn = nil; return }
        learning = id
        midi.learn = { msg, device in
            learning = nil
            guard let i = model.settings.midi.mappings.firstIndex(where: { $0.id == id }) else { return }
            model.settings.midi.mappings[i].kind = msg.kind; model.settings.midi.mappings[i].number = msg.number; model.settings.midi.mappings[i].channel = msg.channel; model.settings.midi.mappings[i].device = device
        }
    }
}

struct OSCSettingsPage: View {
    @ObservedObject var model: AutomationModel
    @ObservedObject var osc: OSCService
    @State private var address = ""
    @State private var showsExamples = false
    private static let examples: [(String, String)] = [
        ("/amvon/next, /amvon/previous", "Change the slide"), ("/amvon/slide 5", "Slide 5 of the presentation on air"), ("/amvon/clear, /amvon/clear/media", "Clear everything or one layer"),
        ("/amvon/macro \"Name\"", "Also look, media and audio"), ("/amvon/timer/start \"Name\"", "Also stop and reset"), ("/amvon/message \"Name\" 1", "1 shows, 0 hides. Also prop"),
        ("/amvon/stage \"Text\"", "Message for the stage"), ("/amvon/transport/audio/toggle", "Also play, pause, seek and skip"),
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
                if showsExamples { Grid(alignment: .leadingFirstTextBaseline, horizontalSpacing: DS.Space.xl, verticalSpacing: DS.Space.m) { ForEach(Self.examples, id: \.0) { e in GridRow { Text(e.0).font(DS.mono).textSelection(.enabled); Text(e.1).font(DS.small).foregroundStyle(DS.ink3) } } } }
            }
        }
    }
    private var valid: Bool { address.contains(".") && isAddress(address.trimmingCharacters(in: .whitespaces)) }
    private func add() { let a = address.trimmingCharacters(in: .whitespaces); guard valid, !model.settings.osc.allowed.contains(a) else { return }; model.settings.osc.allowed.append(a); address = "" }
}
