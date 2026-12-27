import SwiftUI
import Core
import Render

/// What plays now, and recording.
struct TransportPanel: View {
    let engine: MediaEngine
    @ObservedObject var video: TransportLane
    @ObservedObject var audio: TransportLane
    init(_ e: MediaEngine) { engine = e; video = e.video; audio = e.audio }
    var body: some View {
        VStack(spacing: 0) {
            if video.item == nil, audio.item == nil {
                HStack(spacing: DS.Space.m) {
                    Image(systemName: "play.circle").font(DS.body); Text("Nothing is playing").font(DS.small); Spacer(minLength: 0); RecordControl(engine: engine, recorder: engine.recorder)
                }.foregroundStyle(DS.ink3).padding(.leading, DS.Space.xl).padding(.trailing, DS.Space.m).frame(height: 44)
            } else {
                if video.item != nil { LaneView(engine: engine, lane: video) }
                if video.item != nil, audio.item != nil { Hairline() }
                if audio.item != nil { LaneView(engine: engine, lane: audio) }
                Hairline()
                HStack { Spacer(minLength: 0); RecordControl(engine: engine, recorder: engine.recorder) }.padding(.horizontal, DS.Space.m).frame(height: 44)
            }
        }
    }
}
struct LaneView: View {
    let engine: MediaEngine
    @ObservedObject var lane: TransportLane
    @ObservedObject var settings: SettingsBox
    init(engine: MediaEngine, lane: TransportLane) { self.engine = engine; self.lane = lane; settings = engine.settings }
    var body: some View {
        if let item = lane.item {
            let layer = lane.layer, jump = settings.value.jump, runs = lane.duration != nil
            VStack(spacing: 2) {
                HStack(spacing: DS.Space.m) {
                    Image(systemName: item.kind == .audio ? "music.note" : item.kind == .image ? "photo" : "film").font(DS.caption).foregroundStyle(DS.ink3).frame(width: 14)
                    Text(item.name).font(DS.strong).lineLimit(1).truncationMode(.middle)
                    Spacer(minLength: 0)
                    if item.playback != .stop { Image(systemName: item.playback.symbol).font(DS.caption).foregroundStyle(DS.ink3).help(item.playback.title) }
                    IconButton("slider.horizontal.3", "Edit “\(item.name)”", size: 28) { engine.inspect(item.id) }.opacity(engine.library.item(item.id) == nil ? 0 : 1).disabled(engine.library.item(item.id) == nil)
                    IconButton("xmark", item.kind == .audio ? "Clear audio" : "Clear media", size: 28) { engine.context.commands.run(.clear(layer)) }
                }.frame(height: 28)
                if case .failed(let why) = lane.phase {
                    Text(why).font(DS.small).foregroundStyle(DS.bad).frame(maxWidth: .infinity, alignment: .leading).fixedSize(horizontal: false, vertical: true).padding(.bottom, DS.Space.s)
                } else if runs {
                    Scrubber(label: "Position", position: lane.position, duration: lane.duration ?? 0, from: item.inPoint, to: lane.end, markers: item.settings.markers) { engine.perform(.seek($0), on: layer) }
                    // In a narrow column the rarer jumps give way; they stay in the Media menu.
                    ViewThatFits(in: .horizontal) { buttons(item, jump, all: true); buttons(item, jump, all: false) }
                }
            }.padding(.leading, DS.Space.l).padding(.trailing, DS.Space.m).padding(.vertical, DS.Space.s)
        }
    }
    private func buttons(_ item: MediaItem, _ jump: Double, all: Bool) -> some View {
        let layer = lane.layer, font = DS.digits((lane.duration ?? 0) >= 3600 ? 12 : 15), elapsed = elapsedText(lane.position - item.inPoint)
        return HStack(spacing: 0) {
            Text(elapsed).font(font).foregroundStyle(DS.ink2).fixedSize().frame(minWidth: 44, alignment: .leading).accessibilityLabel("Elapsed").accessibilityValue(elapsed)
            Spacer(minLength: 2)
            if layer == .audio, all { IconButton("backward.end", "Previous track", size: 28) { engine.step(-1, on: layer) } }
            IconButton("gobackward.\(jumpSymbol(jump))", "Back \(Int(jump)) seconds", size: 28) { engine.perform(.skip(-jump), on: layer) }
            IconButton(lane.isPlaying ? "pause.fill" : "play.fill", lane.isPlaying ? "Pause" : "Play", size: 34) { engine.perform(.toggle, on: layer) }
            IconButton("goforward.\(jumpSymbol(jump))", "Forward \(Int(jump)) seconds", size: 28) { engine.perform(.skip(jump), on: layer) }
            if layer == .audio { IconButton("forward.end", "Next track", size: 28) { engine.step(1, on: layer) } }
            if all { IconButton("forward.end.alt", "Go to the last 30 seconds", size: 28) { engine.jumpToLast(30, on: layer) } }
            if !item.settings.markers.isEmpty { IconButton("bookmark", lane.nextMarker.map { "Next marker: \($0.name.isEmpty ? clockText($0.time) : $0.name)" } ?? "No more markers", size: 28) { engine.jumpToNextMarker(on: layer) }.disabled(lane.nextMarker == nil) }
            Spacer(minLength: 2)
            Text("−" + clockText(lane.remaining)).font(font).foregroundStyle(DS.ink2).fixedSize().frame(minWidth: 44, alignment: .trailing).accessibilityLabel("Remaining").accessibilityValue(clockText(lane.remaining))
        }
    }
    /// Symbols exist for a few lengths only; the tooltip always gives the exact one.
    private func jumpSymbol(_ s: Double) -> String { [5, 10, 15, 30, 45, 60, 75, 90].contains(Int(s)) ? "\(Int(s))" : "15" }
}
struct RecordControl: View {
    let engine: MediaEngine
    @ObservedObject var recorder: Recorder
    var body: some View {
        let on = recorder.phase == .recording
        HStack(spacing: DS.Space.m) {
            if recorder.phase != .idle {
                Text(recorder.phase == .finishing ? "Saving…" : elapsedText(recorder.elapsed)).font(recorder.phase == .finishing ? DS.small : DS.digits(15)).foregroundStyle(DS.ink)
                if recorder.dropped > 0 { Text("\(recorder.dropped) dropped").font(DS.caption).foregroundStyle(DS.warn).help("Frames that were not written because this Mac was too busy") }
                if recorder.lowSpace, let f = recorder.freeBytes { Text("\(f.formatted(.byteCount(style: .file))) left").font(DS.caption).foregroundStyle(DS.warn).help("The disk is filling up") }
            }
            // Recording counts as on air, so it is red as long as it runs.
            Button { engine.context.commands.run(.record(!on)) } label: { HStack(spacing: DS.Space.s) { Image(systemName: on ? "stop.fill" : "record.circle"); Text(on ? "Stop" : "Record") } }.buttonStyle(.ds(on ? .live : .outline)).disabled(recorder.phase == .finishing).help(on ? "Stop recording \(recorder.screenName)" : "Record the audience screen")
        }
    }
}
