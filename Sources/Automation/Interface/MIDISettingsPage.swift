import SwiftUI
import Core
import Render

/// Devices, and what notes and buttons do.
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
                ForEach(model.settings.midi.mappings) { m in line(binding(m)); Hairline().padding(.vertical, DS.Space.xs) }
                if model.settings.midi.mappings.isEmpty { Text("Nothing is mapped yet").foregroundStyle(DS.ink3).frame(minHeight: DS.Height.row) }
                Button { model.midiUndo.step { model.editLines("Add line") { $0.append(MIDIMapping(channel: nil, kind: .note, number: 60, command: nil)) } } } label: { Label("Add a line", systemImage: "plus") }.buttonStyle(.ds(.outline))
            }
        }.background(WindowUndo { [undo = model.midiUndo] in undo.lists }).onDisappear { if learning != nil { midi.learn = nil } }
    }
    private func binding(_ m: MIDIMapping) -> Binding<MIDIMapping> {
        Binding(get: { model.settings.midi.mappings.first { $0.id == m.id } ?? m }, set: { new in model.editLines("Change line", as: "\(m.id)") { l in if let i = l.firstIndex(where: { $0.id == m.id }) { l[i] = new } } })
    }
    private func delete(_ m: MIDIMapping) {
        if learning == m.id { toggleLearn(m.id) }
        model.midiUndo.step { model.editLines("Delete line") { $0.removeAll { $0.id == m.id } } }; model.context.postUndoable("Deleted a line.", by: model.midiUndo)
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
                if kind == .note { Text(MIDIWords.note(m.wrappedValue.number)).font(DS.small).foregroundStyle(DS.ink3) }
                Choice("Channel", m.channel, [(nil, "Any channel")] + (1...16).map { (Optional($0), "Channel \($0)") }, look: .pill)
                Spacer(minLength: 0)
                Button(learning == id ? "Press a key…" : "Learn") { toggleLearn(id) }.buttonStyle(.ds(.outline)).disabled(!model.settings.midi.isOn).help(model.settings.midi.isOn ? "Take the next key or button from the device. A pedal or fader acts once when it passes the middle." : "Turn MIDI on first")
                IconButton("trash", "Delete this line") { delete(m.wrappedValue) }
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
            model.midiUndo.step { model.editLines("Learn") { l in if let i = l.firstIndex(where: { $0.id == id }) { l[i].kind = msg.kind; l[i].number = msg.number; l[i].channel = msg.channel; l[i].device = device } } }
        }
    }
}
