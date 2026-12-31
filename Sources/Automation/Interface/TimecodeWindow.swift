import SwiftUI
import UniformTypeIdentifiers
import Core
import Render

struct TimecodeWindow: View {
    @ObservedObject var model: AutomationModel
    @ObservedObject var timecode: TimecodeService
    @ObservedObject var player: TimelinePlayer
    @ObservedObject var library: TimelineLibrary
    @State private var inputs: [(id: String, name: String)] = []
    init(_ m: AutomationModel) { model = m; timecode = m.timecode; player = m.player; library = m.player.library }

    var body: some View {
        VStack(spacing: 0) {
            VStack(spacing: DS.Space.l) {
                Text(timecode.current?.text ?? "00:00:00:00").font(DS.digits(76)).foregroundStyle(timecode.state == .locked ? DS.ink : DS.ink4).accessibilityLabel("Timecode").accessibilityValue(timecode.current?.text ?? "None")
                status
                Button(timecode.isOn ? "Stop reading" : "Start reading") { timecode.isOn ? timecode.stop() : timecode.start() }.buttonStyle(.ds(timecode.isOn ? .outline : .primary)).keyboardShortcut(.space, modifiers: [])
                if timecode.settings.source == .file, timecode.isOn { Capsule().fill(DS.line2).frame(width: 320, height: 3).overlay(alignment: .leading) { Capsule().fill(.white).frame(width: 320 * min(1, max(0, timecode.progress))) }.accessibilityElement().accessibilityLabel("Position in the file").accessibilityValue(timecode.progress.formatted(.percent.precision(.fractionLength(0)))) }
            }.frame(maxWidth: .infinity).padding(.vertical, 36)
            Hairline()
            HStack(alignment: .top, spacing: DS.Space.xxl) { source.frame(maxWidth: .infinity); timelines.frame(maxWidth: .infinity) }.padding(DS.Space.xl)
            Spacer(minLength: 0)
        }.toggleStyle(.ds).onAppear { inputs = TimecodeService.inputs() }
    }
    private var source: some View {
        Block("Source") {
            Field("Read from") { Choice("Read from", $timecode.settings.source, TimecodeSettings.Source.allCases.map { ($0, $0.title) }, look: .pill) }
            switch timecode.settings.source {
            case .file:
                Field("File") { Button(timecode.settings.file.map { URL(fileURLWithPath: $0).lastPathComponent } ?? "Choose…", action: chooseFile).buttonStyle(.ds(.outline)).truncationMode(.middle).help("Choose a sound file with recorded timecode") }
                channel
            case .input:
                Field("Input") { Choice("Input", $timecode.settings.device, [(nil, "System default")] + inputs.map { (Optional($0.id), $0.name) }, look: .pill) }
                channel
                Hint("macOS asks for permission when you start reading.")
            case .midi:
                if model.settings.midi.isOn { Hint("Reads any MIDI device that sends timecode.") } else { Field("MIDI is off") { Button("Turn on MIDI") { model.settings.midi.isOn = true }.buttonStyle(.ds(.outline)) } }
            }
            if timecode.settings.source != .midi { Field("Frames per second") { Choice("Frames per second", $timecode.settings.rate, [(nil, "Automatic")] + Timecode.Rate.allCases.map { (Optional($0), $0.title) }, look: .pill) } }
        }
    }
    private var timelines: some View {
        Block("Timelines") {
            Toggle("Follow incoming timecode", isOn: $timecode.settings.isFollowed).frame(minHeight: DS.Height.control)
            let list = library.store.items.filter(\.followsTimecode).sorted { $0.timecodeStart < $1.timecodeStart }
            if list.isEmpty { Hint("None yet. Turn on “Follow timecode” in a timeline.") }
            ForEach(list) { t in
                let on = player.isFollowing && player.timeline?.id == t.id
                HStack(spacing: DS.Space.m) {
                    Image(systemName: on ? "play.fill" : "clock").font(DS.small).foregroundStyle(on ? DS.ink : DS.ink3).frame(width: 16).accessibilityLabel(on ? "Playing" : "Waiting")
                    Text(library.url(t).deletingPathExtension().lastPathComponent).lineLimit(1); Spacer(minLength: DS.Space.m)
                    Text("\(Timecode(time: t.timecodeStart, rate: .video30).text) to \(Timecode(time: t.timecodeStart + t.end, rate: .video30).text)").font(DS.small).foregroundStyle(DS.ink3).monospacedDigit().lineLimit(1).fixedSize()
                }.frame(minHeight: DS.Height.row)
            }
            Button("Open timeline") { model.context.ui.openWindow("timeline") }.buttonStyle(.ds(.outline)).padding(.top, DS.Space.xs)
        }
    }
    @ViewBuilder private var status: some View {
        switch timecode.state {
        case .off: StateLine("Off", .off)
        case .waiting: StateLine("Waiting for timecode", .busy)
        case .locked: StateLine("Receiving\(timecode.current.map { ", \($0.rate.title) frames per second" } ?? "")", .good)
        case .problem(let s): StateLine(s, .problem)
        }
    }
    private var channel: some View { Field("Channel") { Choice("Channel", $timecode.settings.channel, [(0, "Left (1)"), (1, "Right (2)")] + (2..<8).map { ($0, "\($0 + 1)") }, look: .pill) } }
    private func chooseFile() {
        let p = NSOpenPanel(); p.allowedContentTypes = [.audio]; p.message = "Choose a sound file with recorded timecode"
        if p.runModal() == .OK, let u = p.url { timecode.settings.file = u.path }
    }
}
