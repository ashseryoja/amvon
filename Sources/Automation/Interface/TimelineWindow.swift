import SwiftUI
import AVFoundation
import UniformTypeIdentifiers
import Core
import Render

/// The timeline of a presentation: what it plays with, its transport, the strip over time and the list of cues.
struct TimelineWindow: View {
    let context: AppContext
    @ObservedObject var player: TimelinePlayer
    @ObservedObject var documents: DocumentStore
    @State private var choice = CueChoice()
    @State private var picksPresentation = false
    @State private var keys = ListKeys()
    init(_ m: AutomationModel) { context = m.context; player = m.player; documents = m.context.documents }

    var body: some View {
        VStack(spacing: 0) {
            if let t = player.timeline {
                bar(t); transport(t); Hairline()
                TimelineStrip(player: player, timeline: t, choice: $choice, takeKeys: { keys.take() })
                Hairline(); CueList(context: context, player: player, timeline: t, keys: keys, choice: $choice)
            } else {
                EmptyState("timeline.selection", "Choose a presentation", hint: "Its timeline runs slides and actions in time with sound.") { Button("Choose…") { picksPresentation = true }.buttonStyle(.ds(.primary)).popover(isPresented: $picksPresentation, arrowEdge: .bottom) { picker } }
            }
        }.toggleStyle(.ds).background(WindowUndo { [undo = player.undo] in undo.lists })
            .onAppear { if player.timeline == nil, let u = documents.current?.url ?? player.library.store.items.last.map(player.library.url) { player.open(u) } }
            .onChange(of: player.timeline?.id) { choice.clear() }
    }
    private var picker: some View { PresentationPicker(context: context, player: player) { player.open($0); picksPresentation = false } }
    private func bar(_ t: Timeline) -> some View {
        HStack(spacing: DS.Space.m) {
            let name = player.library.url(t).deletingPathExtension().lastPathComponent
            Button { picksPresentation = true } label: { ChoiceFace(name, symbol: "rectangle.on.rectangle", look: .pill) }
                .buttonStyle(.plain).popover(isPresented: $picksPresentation, arrowEdge: .bottom) { picker }.help("“\(name)”. Click to open the timeline of another presentation").accessibilityLabel("Presentation").accessibilityValue(name)
            if let d = documents.current, d.url != player.document?.url { Button("Use “\(d.url.deletingPathExtension().lastPathComponent)”") { player.open(d.url) }.buttonStyle(.ds()).help("Open the timeline of the presentation in the main window") }
            Spacer()
            Menu {
                ForEach(context.workspace.media.items.filter(\.isAudio)) { p in Section(p.name) { ForEach(p.items) { i in Button(i.name) { setSound(i) } } } }
                Button("Choose a file…", action: chooseSound)
                if t.audio != nil { Divider(); Button("Remove sound") { player.setSound(nil, length: nil) } }
            } label: { ChoiceFace(t.audio?.name ?? "Add sound", symbol: "waveform", isEmpty: t.audio == nil, look: .pill) }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize().help("Sound that plays with this timeline").accessibilityLabel("Sound")
        }.padding([.horizontal, .top], DS.Space.l)
    }
    private func transport(_ t: Timeline) -> some View {
        HStack(spacing: DS.Space.m) {
            IconButton("backward.end.fill", "Back to the beginning (⌘←)") { player.seek(0) }.keyboardShortcut(.leftArrow, modifiers: .command)
            Button { player.isPlaying ? player.pause() : player.play() } label: { Image(systemName: player.isPlaying ? "pause.fill" : "play.fill").frame(width: 24) }.buttonStyle(.ds(.primary)).keyboardShortcut(.space, modifiers: []).help(player.isPlaying ? "Pause (Space)" : "Play (Space)").accessibilityLabel(player.isPlaying ? "Pause" : "Play").disabled(t.end == 0 && !player.isRecording)
            IconButton("repeat", "Start again at the end", active: t.loops) { player.edit("Loop") { $0.loops.toggle() } }
            Button { player.isRecording.toggle() } label: { Label(player.isRecording ? "Recording" : "Record", systemImage: player.isRecording ? "record.circle.fill" : "record.circle") }.buttonStyle(.ds(.outline)).background(player.isRecording ? DS.selected : .clear, in: .capsule).help("Everything you run lands on the timeline at the current time").accessibilityAddTraits(player.isRecording ? .isSelected : [])
            Clock(head: player.head, end: t.end).padding(.leading, DS.Space.m)
            Spacer()
            Toggle("Follow timecode", isOn: Binding(get: { t.followsTimecode }, set: { v in player.edit("Follow timecode") { $0.followsTimecode = v } })).fixedSize().help("Moves with the timecode Amvon receives")
            if t.followsTimecode {
                ValueField("Timecode at the beginning", Binding(get: { t.timecodeStart }, set: { v in player.edit("Timecode start", as: "timecode") { $0.timecodeStart = v } }), help: "Timecode at which this timeline begins", width: 104, alignment: .center, text: { Timecode(time: $0, rate: .video30).text }, parse: { Timecode(text: $0, rate: .video30)?.time }).id(t.id)
            }
        }.padding(DS.Space.l)
    }
    private func chooseSound() {
        let p = NSOpenPanel(); p.allowedContentTypes = [.audio]; p.message = "Choose the sound for this timeline"
        if p.runModal() == .OK, let u = p.url { setSound(MediaItem(name: u.deletingPathExtension().lastPathComponent, path: u.path, kind: .audio)) }
    }
    private func setSound(_ i: MediaItem) {
        let length = (try? AVAudioFile(forReading: URL(fileURLWithPath: i.path))).map { Double($0.length) / $0.processingFormat.sampleRate } ?? 0
        if length > 0 { player.setSound(i, length: length) } else { context.ui.notices.post("“\(i.name)” cannot be read as sound.") }
    }
}
private struct Clock: View {
    @ObservedObject var head: Playhead
    let end: Double
    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: DS.Space.s) {
            Text(TimeText.write(head.position)).font(DS.digits(22)).accessibilityLabel("Position").accessibilityValue(TimeText.write(head.position))
            Text("of \(TimeText.write(end))").font(DS.small).foregroundStyle(DS.ink3).monospacedDigit()
        }
    }
}
