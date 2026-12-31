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
@MainActor func interfaceChoices(_ m: AutomationModel, current: String) -> [(String, String)] {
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
