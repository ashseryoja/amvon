import SwiftUI
import Core
import Render

struct AudioSettings: View {
    @ObservedObject var settings: SettingsBox; @ObservedObject var outputs: AudioDevices
    init(_ e: MediaEngine) { settings = e.settings; outputs = e.outputs }
    private func seconds(_ t: String, _ k: WritableKeyPath<MediaSettings, Double>, _ r: ClosedRange<Double> = 0...30) -> some View {
        Field(t) { NumberField(t, Binding { settings.value[keyPath: k] } set: { settings.value[keyPath: k] = min(r.upperBound, max(r.lowerBound, $0)) }, digits: 1, unit: "s", width: 64, size: .small) }
    }
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.xxl) {
            VStack(spacing: DS.Space.s) {
                SectionLabel("Output")
                Field("Play sound through") { DeviceChoice(settings: settings, outputs: outputs) }
                if settings.value.outputDevice == nil { Field("System output now") { Text(outputs.defaultName).foregroundStyle(DS.ink3) } }
                ValueSlider(title: "Volume", value: $settings.value.masterVolume, range: 0...1, neutral: 1, suffix: " %", scale: 100)
            }
            VStack(spacing: DS.Space.s) { SectionLabel("Fades between tracks"); seconds("Crossfade", \.crossfade); seconds("Fade in from silence", \.fadeIn); seconds("Fade out when cleared", \.fadeOut) }
            VStack(spacing: DS.Space.s) {
                SectionLabel("Tracks and transport")
                Field("New tracks at the end") { Choice("New tracks at the end", $settings.value.audioPlayback, [PlaybackMode.loop, .stop, .next].map { ($0, $0.title(.audio)) }, look: .smallPill) }
                seconds("Jump buttons move by", \.jump, 1...600)
            }
        }
    }
}
struct MediaSettingsPage: View {
    let workspace: Workspace
    @ObservedObject var settings: SettingsBox; @ObservedObject var rules: Store<MediaRules>
    init(_ w: Workspace, _ s: SettingsBox) { workspace = w; settings = s; rules = w.mediaRules }
    var body: some View {
        VStack(spacing: DS.Space.s) {
            SectionLabel("Added files")
            Toggle("Copy added files into the workspace", isOn: Binding { workspace.copiesMedia } set: { workspace.copiesMedia = $0 }).frame(minHeight: DS.Height.control).help("Off: files play from where they are, and nothing is copied. On: added files are copied into the workspace and keep working when the original is moved or a drive is unplugged.")
            Field("Scaling") { Choice("Scaling", $settings.value.importScaling, MediaScaling.choices.map { ($0, $0.title) }, look: .smallPill) }
            Field("Videos at the end") { Choice("Videos at the end", $settings.value.importPlayback, [PlaybackMode.loop, .stop, .next].map { ($0, $0.title(.video)) }, look: .smallPill) }
            Field("Shown") { Choice("Shown", $settings.value.importForeground, MediaPlace.allCases.map { ($0.isForeground, $0.title) }, look: .smallPill) }
        }
    }
}
struct RecordingSettingsPage: View {
    let engine: MediaEngine
    @ObservedObject var settings: SettingsBox; @ObservedObject var recorder: Recorder; @ObservedObject var screens: Store<ScreenSpec>
    @State private var free: Int64?
    init(_ e: MediaEngine) { engine = e; settings = e.settings; recorder = e.recorder; screens = e.context.workspace.screens }
    private var audience: [ScreenSpec] { screens.items.filter { !$0.isStage } }
    var body: some View {
        let s = settings.value.recording, screen = audience.first { $0.id == s.screen } ?? audience.first, size = screen.map { s.size(of: $0.size) }, rate = size.map { s.bitsPerSecond($0) + (s.includesAudio ? Double(s.audioKilobits) * 1000 : 0) }
        VStack(alignment: .leading, spacing: DS.Space.xxl) {
            VStack(spacing: DS.Space.s) {
                SectionLabel("Picture")
                Field("Screen") { Choice("Screen", $settings.value.recording.screen, [(nil, "First audience screen")] + audience.map { ($0.id, $0.name) }, look: .smallPill) }
                Field("Size") { Choice("Size", $settings.value.recording.height, [(0, "Same as the screen"), (2160, "2160 lines"), (1440, "1440 lines"), (1080, "1080 lines"), (720, "720 lines"), (540, "540 lines")], look: .smallPill) }
                Field("Frames per second") { Choice("Frames per second", $settings.value.recording.frameRate, [24, 25, 30, 50, 60].map { ($0, "\($0)") }, look: .smallPill) }
                Field("Format") { Choice("Format", $settings.value.recording.codec, [(.h264, "H.264"), (.hevc, "HEVC"), (.proRes, "ProRes 422")], look: .smallPill) }
                if s.codec != .proRes {
                    Field("File") { Segments($settings.value.recording.container, [.init(.mov, "MOV"), .init(.mp4, "MP4")]) }
                    Field("Bit rate") { HStack(spacing: DS.Space.s) {
                        Choice("Bit rate", Binding { s.megabits == 0 } set: { settings.value.recording.megabits = $0 ? 0 : (size.map { (s.bitsPerSecond($0) / 1e6).rounded() } ?? 10) }, [(true, "Automatic"), (false, "Own")], look: .smallPill)
                        if s.megabits > 0 { NumberField("Bit rate in megabits per second", Binding { s.megabits } set: { settings.value.recording.megabits = min(200, max(0.5, $0)) }, digits: 1, unit: "Mbit/s", width: 92, size: .small) }
                    } }
                }
            }
            VStack(spacing: DS.Space.s) {
                SectionLabel("Sound")
                Toggle("Record media, audio and inputs", isOn: $settings.value.recording.includesAudio).frame(minHeight: DS.Height.control)
                if s.includesAudio { Field("Sound quality") { Choice("Sound quality", $settings.value.recording.audioKilobits, [128, 192, 256, 320].map { ($0, "\($0) kbit/s") }, look: .smallPill) } }
            }
            VStack(spacing: DS.Space.s) {
                SectionLabel("File")
                Field("Folder") { HStack(spacing: DS.Space.s) {
                    Text((s.folderURL.path as NSString).abbreviatingWithTildeInPath).font(DS.small).foregroundStyle(DS.ink3).lineLimit(1).truncationMode(.middle)
                    Button("Choose…") { let p = NSOpenPanel(); p.canChooseDirectories = true; p.canChooseFiles = false; p.canCreateDirectories = true; p.directoryURL = s.folderURL; if p.runModal() == .OK { settings.value.recording.folder = p.url?.path } }.buttonStyle(.ds(.outline))
                } }
                if let free, let rate, rate > 0 {
                    let hours = Double(free) * 8 / rate / 3600
                    Field("Free space") { Text("\(free.formatted(.byteCount(style: .file))), about \(hours >= 2 ? "\(Int(hours)) hours" : "\(max(0, Int(hours * 60))) minutes")").foregroundStyle(free < Recorder.warnBytes ? DS.warn : DS.ink3) }
                }
            }
        }.task(id: s.folder) { free = Recorder.free(at: s.folderURL) }.disabled(recorder.phase != .idle).opacity(recorder.phase == .idle ? 1 : 0.5)
    }
}
