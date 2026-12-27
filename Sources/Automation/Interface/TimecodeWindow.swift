import SwiftUI
import UniformTypeIdentifiers
import Core

struct TimecodeWindow: View {
    @ObservedObject var model: AutomationModel
    @ObservedObject var timecode: TimecodeService
    @ObservedObject var player: TimelinePlayer
    @ObservedObject var library: TimelineLibrary
    @State private var inputs: [(id: String, name: String)] = []
    init(_ m: AutomationModel) { model = m; timecode = m.timecode; player = m.player; library = m.player.library }

    var body: some View {
        VStack(spacing: 0) {
            VStack(spacing: 10) {
                Text(timecode.current?.text ?? "--:--:--:--").font(.system(size: 68, weight: .medium, design: .monospaced)).foregroundStyle(timecode.state == .locked ? Color.primary : .secondary).accessibilityLabel("Timecode")
                status
                Button(timecode.isOn ? "Stop reading" : "Start reading") { timecode.isOn ? timecode.stop() : timecode.start() }.buttonStyle(.borderedProminent).keyboardShortcut(.space, modifiers: [])
                if timecode.settings.source == .file, timecode.isOn { ProgressView(value: timecode.progress).frame(width: 320).accessibilityLabel("Position in the file") }
            }.frame(maxWidth: .infinity).padding(.vertical, 26)
            Divider()
            HStack(alignment: .top, spacing: 0) {
                Form {
                    Section("Source") {
                        Picker("Read from", selection: $timecode.settings.source) { ForEach(TimecodeSettings.Source.allCases, id: \.self) { Text($0.title).tag($0) } }
                        switch timecode.settings.source {
                        case .file:
                            LabeledContent("File") { HStack { Text(timecode.settings.file.map { URL(fileURLWithPath: $0).lastPathComponent } ?? "Not chosen").foregroundStyle(timecode.settings.file == nil ? .secondary : .primary).lineLimit(1).truncationMode(.middle); Button("Choose…", action: chooseFile) } }
                            channel
                        case .input:
                            Picker("Input", selection: $timecode.settings.device) { Text("System default").tag(String?.none); ForEach(inputs, id: \.id) { Text($0.name).tag(Optional($0.id)) } }
                            channel
                            Text("macOS asks for permission to use audio input the first time you start reading.").font(.callout).foregroundStyle(.secondary)
                        case .midi:
                            if model.settings.midi.isOn { Text("Any MIDI device that sends timecode is read.").foregroundStyle(.secondary) } else { HStack { Text("MIDI is off.").foregroundStyle(.secondary); Button("Turn on MIDI") { model.settings.midi.isOn = true } } }
                        }
                        if timecode.settings.source != .midi { Picker("Frames per second", selection: $timecode.settings.rate) { Text("Work out automatically").tag(Timecode.Rate?.none); ForEach(Timecode.Rate.allCases, id: \.self) { Text($0.title).tag(Optional($0)) } } }
                    }
                }.formStyle(.grouped).scrollContentBackground(.hidden).frame(maxWidth: .infinity)
                Divider()
                Form {
                    Section("Timelines that follow") {
                        Toggle("Follow incoming timecode", isOn: $timecode.settings.isFollowed)
                        let list = library.store.items.filter(\.followsTimecode).sorted { $0.timecodeStart < $1.timecodeStart }
                        if list.isEmpty { Text("None yet. Open a timeline and turn on “Follow timecode”.").foregroundStyle(.secondary) }
                        ForEach(list) { t in LabeledContent {
                            Text("\(Timecode(time: t.timecodeStart, rate: .video30).text) to \(Timecode(time: t.timecodeStart + t.end, rate: .video30).text)").monospacedDigit()
                        } label: { HStack { Image(systemName: player.isFollowing && player.timeline?.id == t.id ? "play.fill" : "clock").foregroundStyle(player.isFollowing && player.timeline?.id == t.id ? Color.teal : .secondary); Text(library.url(t).deletingPathExtension().lastPathComponent).lineLimit(1) } } }
                        Button("Open timeline") { model.context.ui.openWindow("timeline") }
                    }
                }.formStyle(.grouped).scrollContentBackground(.hidden).frame(maxWidth: .infinity)
            }.frame(maxHeight: .infinity)
        }.background(Color(red: 0.075, green: 0.086, blue: 0.11)).tint(.teal).onAppear { inputs = TimecodeService.inputs() }
    }
    @ViewBuilder private var status: some View {
        switch timecode.state {
        case .off: Label("Off", systemImage: "circle.slash").foregroundStyle(.secondary)
        case .waiting: Label("Waiting for timecode", systemImage: "hourglass").foregroundStyle(.secondary)
        case .locked: Label("Receiving\(timecode.current.map { ", \($0.rate.title) frames per second" } ?? "")", systemImage: "checkmark.circle.fill").foregroundStyle(.teal)
        case .problem(let s): Label(s, systemImage: "exclamationmark.triangle.fill").foregroundStyle(.orange)
        }
    }
    private var channel: some View { Picker("Channel", selection: $timecode.settings.channel) { Text("Left (1)").tag(0); Text("Right (2)").tag(1); ForEach(2..<8, id: \.self) { Text("\($0 + 1)").tag($0) } } }
    private func chooseFile() {
        let p = NSOpenPanel(); p.allowedContentTypes = [.audio]; p.message = "Choose a sound file with recorded timecode"
        if p.runModal() == .OK, let u = p.url { timecode.settings.file = u.path }
    }
}
