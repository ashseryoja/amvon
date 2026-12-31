import SwiftUI
import Core
import Render

/// What plays now, and recording.
struct TransportPanel: View {
    let engine: MediaEngine
    init(_ e: MediaEngine) { engine = e }
    var body: some View {
        LaneList(engine) { isEmpty in
            if !isEmpty { Hairline() }
            HStack(spacing: DS.Space.m) {
                if isEmpty { Image(systemName: "play.circle").font(DS.body); Text("Nothing is playing").font(DS.small) }
                Spacer(minLength: 0); RecordControl(engine: engine, recorder: engine.recorder)
            }.foregroundStyle(DS.ink3).padding(.leading, DS.Space.xl).padding(.trailing, DS.Space.m).frame(height: 44)
        }
    }
}
struct LaneView: View {
    let engine: MediaEngine, inspects: Bool
    @ObservedObject var lane: TransportLane
    @ObservedObject var settings: SettingsBox
    @State private var width = 0.0
    init(engine: MediaEngine, lane: TransportLane, inspects: Bool = true) { self.engine = engine; self.lane = lane; self.inspects = inspects; settings = engine.settings }
    var body: some View {
        if let item = lane.item {
            let layer = lane.layer, jump = settings.value.jump, runs = lane.duration != nil
            VStack(spacing: 2) {
                HStack(spacing: DS.Space.m) {
                    Image(systemName: layer == .videoInput ? "globe" : layer == .announcements ? "megaphone" : item.kind == .audio ? "music.note" : item.kind == .image ? "photo" : "film").font(DS.caption).foregroundStyle(DS.ink3).frame(width: 14)
                    Text(item.name).font(DS.strong).lineLimit(1).truncationMode(.middle)
                    Spacer(minLength: 0)
                    if item.playback != .stop, layer != .videoInput, layer != .audio || engine.dj.current == nil { Image(systemName: item.playback.symbol).font(DS.caption).foregroundStyle(DS.ink3).help(MediaEnd.now(item)) }
                    if inspects { IconButton("slider.horizontal.3", "Edit “\(item.name)”", size: 28) { engine.inspect(item.id) }.opacity(engine.library.item(item.id) == nil ? 0 : 1).disabled(engine.library.item(item.id) == nil) }
                    IconButton("xmark", layer == .videoInput ? "Take the page off the screen" : layer == .announcements ? "Clear announcements" : item.kind == .audio ? "Clear audio" : "Clear media", size: 28) { engine.context.commands.run(.clear(layer)) }
                }.frame(height: 28)
                if let back = lane.back {
                    HStack(spacing: DS.Space.m) {
                        Image(systemName: "arrow.uturn.backward").frame(width: 14)
                        Text("Then “\(back)”").lineLimit(1).truncationMode(.middle)
                        Spacer(minLength: 0)
                        Button("Go back now") { engine.goBack(on: layer) }.buttonStyle(.plain).foregroundStyle(DS.ink2).fixedSize().help("End “\(item.name)” and go on with “\(back)”")
                    }.font(DS.caption).foregroundStyle(DS.ink3).padding(.trailing, DS.Space.s).padding(.bottom, DS.Space.xs)
                }
                if case .failed(let why) = lane.phase {
                    Text(why).font(DS.small).foregroundStyle(DS.bad).frame(maxWidth: .infinity, alignment: .leading).fixedSize(horizontal: false, vertical: true).padding(.bottom, DS.Space.s)
                } else if runs {
                    LaneScrubber(clock: lane.clock, lane: lane, item: item) { engine.perform(.seek($0), on: layer) }.padding(.trailing, DS.Space.l - DS.Space.m)
                    // In a narrow column the rarer jumps give way; they stay in the Media menu.
                    buttons(item, jump, all: width >= room(item)).onGeometryChange(for: Double.self) { $0.size.width } action: { width = $0 }.padding(.trailing, DS.Space.l - DS.Space.m)
                }
            }.padding(.leading, DS.Space.l).padding(.trailing, DS.Space.m).padding(.vertical, DS.Space.s)
        }
    }
    /// Width of both times and every button: known in advance, so nothing has to be tried out while the time runs.
    private func room(_ item: MediaItem) -> Double { 34 + 28 * Double((lane.layer == .audio ? 5 : 3) + (item.settings.markers.isEmpty ? 0 : 1)) + ((lane.duration ?? 0) >= 3600 ? 130 : 105) }
    private func buttons(_ item: MediaItem, _ jump: Double, all: Bool) -> some View {
        let layer = lane.layer
        return HStack(spacing: 0) {
            LaneTime(clock: lane.clock, lane: lane, item: item, counts: .up)
            Spacer(minLength: 2)
            if layer == .audio, all { IconButton("backward.end", "Previous track", size: 28) { engine.step(-1, on: layer) } }
            IconButton(jumpSymbol("gobackward", jump), "Back \(jump.formatted()) seconds", size: 28) { engine.perform(.skip(-jump), on: layer) }
            IconButton(lane.isPlaying ? "pause.fill" : "play.fill", lane.isPlaying ? "Pause" : "Play", size: 34) { engine.perform(.toggle, on: layer) }
            IconButton(jumpSymbol("goforward", jump), "Forward \(jump.formatted()) seconds", size: 28) { engine.perform(.skip(jump), on: layer) }
            if layer == .audio { IconButton("forward.end", "Next track", size: 28) { engine.step(1, on: layer) } }
            if all { IconButton("forward.end.alt", "Go to the last 30 seconds", size: 28) { engine.jumpToLast(30, on: layer) } }
            if !item.settings.markers.isEmpty { MarkerButton(clock: lane.clock, lane: lane) { engine.jumpToNextMarker(on: layer) } }
            Spacer(minLength: 2)
            LaneTime(clock: lane.clock, lane: lane, item: item, counts: .down)
        }
    }
    /// Symbols with a number exist for a few lengths only. For the others the arrow says enough, and the tooltip how far.
    private func jumpSymbol(_ arrow: String, _ s: Double) -> String { [5, 10, 15, 30, 45, 60, 75, 90].contains(s) ? "\(arrow).\(Int(s))" : arrow }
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

// These watch the running clock, so that ten times a second only they are drawn again and nothing around them is laid out.
private struct LaneScrubber: View {
    @ObservedObject var clock: LaneClock
    let lane: TransportLane, item: MediaItem, seek: (Double) -> Void
    var body: some View { Scrubber(label: "Position", position: clock.position, duration: lane.duration ?? 0, from: item.inPoint, to: lane.end, markers: item.settings.markers, seek: seek) }
}
private struct LaneTime: View {
    enum Direction { case up, down }
    @ObservedObject var clock: LaneClock
    let lane: TransportLane, item: MediaItem, counts: Direction
    var body: some View {
        let total = lane.duration ?? 0, text = counts == .up ? elapsedText(clock.position - item.inPoint) : clockText(lane.remaining), sign = counts == .down ? "−" : ""
        // The longest time gives the size, the running one is laid over it.
        Text(sign + String(clockText(total).map { $0.isNumber ? "0" : $0 })).hidden().fixedSize().frame(minWidth: 44)
            .overlay(alignment: counts == .up ? .leading : .trailing) { Text(sign + text).fixedSize() }
            .font(DS.digits(total >= 3600 ? 12 : 15)).foregroundStyle(DS.ink2)
            .accessibilityElement().accessibilityLabel(counts == .up ? "Elapsed" : "Remaining").accessibilityValue(text)
    }
}
private struct MarkerButton: View {
    @ObservedObject var clock: LaneClock
    let lane: TransportLane, action: () -> Void
    var body: some View {
        let next = lane.nextMarker
        IconButton("bookmark", next.map { "Next marker: \($0.name.isEmpty ? clockText($0.time) : $0.name)" } ?? "No more markers", size: 28, action: action).disabled(next == nil)
    }
}
