import SwiftUI
import CoreImage.CIFilterBuiltins
import Core

struct NetworkSettingsPage: View {
    @ObservedObject var model: AutomationModel
    @State private var shown = Role.control
    @State private var newPassword = ""
    @State private var editing: Role?
    @State private var forgetAll = false
    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            Text("Network").font(.title2.bold())
            PageSection("Web remote", note: "Control the show from a phone, tablet or another computer in a browser. Traffic is not encrypted, so use a network you trust.") {
                Toggle("Allow control over the network", isOn: $model.settings.network.isOn)
                HStack {
                    Picker("Listen on", selection: $model.settings.network.interface) {
                        Text("Every network").tag("")
                        ForEach(model.interfaces) { Text($0.isLocal ? "This Mac only" : "\($0.title) (\($0.address))").tag($0.name) }
                        if !model.settings.network.interface.isEmpty, !model.interfaces.contains(where: { $0.name == model.settings.network.interface }) { Text("\(model.settings.network.interface), not connected").tag(model.settings.network.interface) }
                    }.fixedSize()
                    Text("Port").padding(.leading, 8); PortField(port: $model.settings.network.port)
                }
                status
            }
            if case .running = model.serverState { connect }
            PageSection("Access", note: "Each device enters a code once and stays connected for 30 days after its last visit. Making a new code does not disconnect devices that are already paired.") {
                access(.control, "Remote control", "Can change slides and everything else")
                Divider()
                access(.view, "View only", "Can see slides, timers and the stage view")
            }
            devices
        }
    }
    @ViewBuilder private var status: some View {
        switch model.serverState {
        case .stopped: Label("Off", systemImage: "circle.slash").foregroundStyle(.secondary)
        case .starting: Label("Starting…", systemImage: "hourglass").foregroundStyle(.secondary)
        case .running: Label(model.sockets.isEmpty ? "On. Nobody is connected now." : "On. Connected now: \(model.sockets.count)", systemImage: "checkmark.circle.fill").foregroundStyle(.teal)
        case .failed(let s): Label(s, systemImage: "exclamationmark.triangle.fill").foregroundStyle(.orange)
        }
    }
    private var connect: some View {
        PageSection("Connect a device") {
            HStack(alignment: .top, spacing: 18) {
                if let a = model.addresses.first { QRCode(text: a + (model.codes[shown].map { "#code=\($0)" } ?? "")).frame(width: 164, height: 164) }
                VStack(alignment: .leading, spacing: 10) {
                    Picker("Access", selection: $shown) { Text("Remote control").tag(Role.control); if model.settings.access.view != nil { Text("View only").tag(Role.view) } }.pickerStyle(.segmented).labelsHidden().fixedSize()
                    Text(model.codes[shown] == nil ? "Scan this with a phone on the same network, or type the address, then enter the code." : "Scan this with a phone on the same network. The picture includes the code, so show it only to people you trust.").fixedSize(horizontal: false, vertical: true)
                    ForEach(model.addresses, id: \.self) { a in HStack { Text(a).font(.body.monospaced()).textSelection(.enabled); CopyButton(text: a, what: "address") } }
                    if let first = model.addresses.first { Text("Stage view: \(first)stage").font(.callout).foregroundStyle(.secondary).textSelection(.enabled) }
                }
            }
        }
    }
    @ViewBuilder private func access(_ r: Role, _ title: String, _ note: String) -> some View {
        let secret = r == .control ? model.settings.access.control : model.settings.access.view
        HStack(alignment: .firstTextBaseline) {
            VStack(alignment: .leading, spacing: 2) { Text(title); Text(note).font(.callout).foregroundStyle(.secondary) }
            Spacer()
            if let c = model.codes[r] { Text(c).font(.title3.monospaced().bold()).textSelection(.enabled); CopyButton(text: c, what: "code") }
            else { Text(secret == nil ? "Off" : secret!.isCode ? "Code is set" : "Password is set").foregroundStyle(.secondary) }
            Button(secret == nil ? "Make a code" : "New code") { model.newCode(r) }.help("Makes a new code and shows it until Amvon quits")
            Button("Password…") { newPassword = ""; editing = r }.popover(isPresented: Binding(get: { editing == r }, set: { if !$0 { editing = nil } })) {
                VStack(alignment: .leading, spacing: 10) {
                    Text("Use your own password instead of a code").font(.headline)
                    SecureField("At least 8 characters", text: $newPassword).frame(width: 260).onSubmit { save(r) }
                    HStack { Spacer(); Button("Cancel") { editing = nil }; Button("Set password") { save(r) }.keyboardShortcut(.defaultAction).disabled(newPassword.count < 8) }
                }.padding(16)
            }
            if r == .view, secret != nil { Button("Turn off") { model.turnOff(.view); shown = .control }.help("Removes the view-only code and disconnects its devices") }
        }
    }
    private func save(_ r: Role) { guard newPassword.count >= 8, newPassword.utf8.count <= 200 else { return }; model.setPassword(newPassword, r); newPassword = ""; editing = nil }
    private var devices: some View {
        PageSection("Paired devices") {
            let list = model.settings.access.devices.sorted { $0.lastSeen > $1.lastSeen }
            if list.isEmpty { Text("No devices yet. Turn on control over the network and scan the code.").foregroundStyle(.secondary) }
            ForEach(list) { d in
                HStack {
                    Image(systemName: model.sockets[d.id] == nil ? "circle" : "circle.fill").font(.caption2).foregroundStyle(model.sockets[d.id] == nil ? Color.secondary : .teal).accessibilityLabel(model.sockets[d.id] == nil ? "Not connected" : "Connected")
                    VStack(alignment: .leading, spacing: 1) { Text(d.name); Text("\(d.role == .control ? "Remote control" : "View only"), paired \(d.created.formatted(date: .abbreviated, time: .shortened))").font(.callout).foregroundStyle(.secondary) }
                    Spacer(); Button("Forget") { model.auth.revoke([d.id]) }.help("This device will have to enter a code again")
                }
            }
            if list.count > 1 {
                Button("Forget all devices…") { forgetAll = true }.confirmationDialog("Forget all \(list.count) devices?", isPresented: $forgetAll) { Button("Forget all", role: .destructive) { model.auth.revoke(Set(list.map(\.id))) } } message: { Text("Everyone has to enter a code again.") }
            }
        }
    }
}
struct CopyButton: View {
    let text: String, what: String
    var body: some View { Button { NSPasteboard.general.clearContents(); NSPasteboard.general.setString(text, forType: .string) } label: { Image(systemName: "doc.on.doc") }.buttonStyle(.borderless).help("Copy \(what)").accessibilityLabel("Copy \(what)") }
}
struct QRCode: View {
    let text: String
    var body: some View {
        if let i = Self.image(text) { Image(decorative: i, scale: 1).interpolation(.none).resizable().padding(10).background(.white, in: .rect(cornerRadius: 10)).accessibilityLabel("Code with the address of the web remote") }
    }
    static func image(_ s: String) -> CGImage? {
        let f = CIFilter.qrCodeGenerator(); f.message = Data(s.utf8); f.correctionLevel = "M"
        return f.outputImage.flatMap { CIContext().createCGImage($0, from: $0.extent) }
    }
}

struct MIDISettingsPage: View {
    @ObservedObject var model: AutomationModel
    @ObservedObject var midi: MIDIService
    @State private var learning: UUID?
    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            Text("MIDI").font(.title2.bold())
            PageSection("Devices", note: "Other programs on this Mac can also use the port called “Amvon”.") {
                Toggle("Use MIDI", isOn: $model.settings.midi.isOn)
                if let e = midi.error { Label(e, systemImage: "exclamationmark.triangle.fill").foregroundStyle(.orange) }
                if model.settings.midi.isOn {
                    HStack(alignment: .top, spacing: 30) {
                        VStack(alignment: .leading, spacing: 6) {
                            Text("Listen to").foregroundStyle(.secondary)
                            ForEach(midi.inputs) { d in Toggle(d.name, isOn: Binding(get: { !model.settings.midi.mutedInputs.contains(d.name) }, set: { if $0 { model.settings.midi.mutedInputs.remove(d.name) } else { model.settings.midi.mutedInputs.insert(d.name) } })) }
                            if midi.inputs.isEmpty { Text("No devices are plugged in").foregroundStyle(.tertiary) }
                        }.frame(maxWidth: .infinity, alignment: .leading)
                        VStack(alignment: .leading, spacing: 6) {
                            Text("Send to").foregroundStyle(.secondary)
                            ForEach(midi.outputs) { d in Toggle(d.name, isOn: Binding(get: { model.settings.midi.outputs.contains(d.name) }, set: { if $0 { model.settings.midi.outputs.insert(d.name) } else { model.settings.midi.outputs.remove(d.name) } })) }
                            if midi.outputs.isEmpty { Text("No devices are plugged in").foregroundStyle(.tertiary) }
                        }.frame(maxWidth: .infinity, alignment: .leading)
                    }
                    if let l = midi.lastReceived { Text("Last received: \(l.text), from \(l.device)").font(.callout).foregroundStyle(.secondary) }
                }
            }
            PageSection("What notes and buttons do", note: "Press Learn, then a key or button on the device. A pedal or fader acts once when it passes the middle.") {
                ForEach($model.settings.midi.mappings) { $m in
                    HStack(spacing: 8) {
                        Toggle("On", isOn: $m.isOn).labelsHidden().help("Use this line")
                        Picker("Message", selection: $m.kind) { Text("Note").tag(MIDIMessage.Kind.note); Text("Control").tag(MIDIMessage.Kind.control); Text("Program").tag(MIDIMessage.Kind.program) }.labelsHidden().frame(width: 92)
                        Stepper(value: $m.number, in: 0...127) { Text(m.kind == .note ? "\(MIDIMessage.noteName(m.number)) (\(m.number))" : "\(m.kind == .program ? m.number + 1 : m.number)").monospacedDigit().frame(width: 62, alignment: .trailing) }.help("Note, control or program number")
                        Picker("Channel", selection: $m.channel) { Text("Any channel").tag(Int?.none); ForEach(1...16, id: \.self) { Text("Channel \($0)").tag(Optional($0)) } }.labelsHidden().frame(width: 116)
                        CommandField(context: model.context, command: $m.command)
                        Button(learning == m.id ? "Press a key…" : "Learn") { toggleLearn(m.id) }.frame(width: 92).disabled(!model.settings.midi.isOn).help(model.settings.midi.isOn ? "Take the next key or button from the device" : "Turn MIDI on first")
                        Button { model.settings.midi.mappings.removeAll { $0.id == m.id } } label: { Image(systemName: "trash") }.buttonStyle(.borderless).help("Delete this line").accessibilityLabel("Delete this line")
                    }
                    if let d = m.device { HStack { Text("Only from \(d)").font(.callout).foregroundStyle(.secondary); Button("From any device") { m.device = nil }.buttonStyle(.link).font(.callout) }.padding(.leading, 26) }
                }
                if model.settings.midi.mappings.isEmpty { Text("Nothing is mapped yet.").foregroundStyle(.secondary) }
                Button { model.settings.midi.mappings.append(MIDIMapping(channel: nil, kind: .note, number: 60, command: nil)) } label: { Label("Add a line", systemImage: "plus") }
            }
        }.onDisappear { if learning != nil { midi.learn = nil } }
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
    private static let examples: [(String, String)] = [
        ("/amvon/next, /amvon/previous", "Change the slide"), ("/amvon/slide 5", "Show slide 5 of the presentation on air"), ("/amvon/clear, /amvon/clear/media", "Clear everything or one layer"),
        ("/amvon/macro \"Name\"", "Run a macro. Looks, media and audio work the same way"), ("/amvon/timer/start \"Name\"", "Also stop and reset"), ("/amvon/message \"Name\" 1", "1 shows, 0 hides. Props work the same way"),
        ("/amvon/stage \"Text\"", "Message for the stage"), ("/amvon/transport/audio/toggle", "Also play, pause, seek and skip with seconds"),
    ]
    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            Text("OSC").font(.title2.bold())
            PageSection("Receive OSC", note: "For lighting desks, sound consoles and show controllers. This protocol has no password: only the addresses below are listened to.") {
                Toggle("Receive OSC messages", isOn: $model.settings.osc.isOn)
                HStack {
                    Picker("Listen on", selection: $model.settings.osc.interface) {
                        ForEach(model.interfaces) { Text($0.isLocal ? "This Mac only" : "\($0.title) (\($0.address))").tag($0.name) }
                        if !model.interfaces.contains(where: { $0.name == model.settings.osc.interface }) { Text("\(model.settings.osc.interface), not connected").tag(model.settings.osc.interface) }
                    }.fixedSize()
                    Text("Port").padding(.leading, 8); PortField(port: $model.settings.osc.port)
                }
                switch osc.state {
                case .off: Label("Off", systemImage: "circle.slash").foregroundStyle(.secondary)
                case .on(let a, let p): Label("Listening on \(a), port \(String(p))", systemImage: "checkmark.circle.fill").foregroundStyle(.teal)
                case .failed(let s): Label(s, systemImage: "exclamationmark.triangle.fill").foregroundStyle(.orange)
                }
                if let l = osc.last { Text("Last: \(l.text)").font(.callout).foregroundStyle(.secondary) }
                if let e = model.lastOSCError { Text(e).font(.callout).foregroundStyle(.orange) }
            }
            PageSection("Who may send") {
                ForEach(model.settings.osc.allowed, id: \.self) { a in
                    HStack { Text(a == "127.0.0.1" ? "This Mac (127.0.0.1)" : a).monospacedDigit(); Spacer()
                        Button { model.settings.osc.allowed.removeAll { $0 == a } } label: { Image(systemName: "minus.circle") }.buttonStyle(.borderless).help("Stop listening to \(a)").accessibilityLabel("Remove \(a)") }
                }
                if model.settings.osc.allowed.isEmpty { Text("Nobody. Add the address of a device to hear it.").foregroundStyle(.secondary) }
                HStack { TextField("Address, such as 192.168.1.20", text: $address).textFieldStyle(.roundedBorder).frame(width: 240).onSubmit(add); Button("Add", action: add).disabled(!valid) }
            }
            PageSection("Addresses") {
                Grid(alignment: .leadingFirstTextBaseline, horizontalSpacing: 18, verticalSpacing: 6) { ForEach(Self.examples, id: \.0) { e in GridRow { Text(e.0).font(.callout.monospaced()).textSelection(.enabled); Text(e.1).font(.callout).foregroundStyle(.secondary) } } }
            }
        }
    }
    private var valid: Bool { address.contains(".") && isAddress(address.trimmingCharacters(in: .whitespaces)) }
    private func add() { let a = address.trimmingCharacters(in: .whitespaces); guard valid, !model.settings.osc.allowed.contains(a) else { return }; model.settings.osc.allowed.append(a); address = "" }
}
