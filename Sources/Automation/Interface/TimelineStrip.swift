import SwiftUI
import Core
import ProFormat
import Render

/// A timeline drawn along the time: the ruler, slides, actions and the sound. While it plays, the strip follows the playhead.
struct TimelineStrip: View {
    @ObservedObject var player: TimelinePlayer
    let timeline: Timeline
    @Binding var choice: CueChoice
    /// The list below takes the keys, so that the arrows and Delete go on from what was clicked here.
    let takeKeys: () -> Void
    /// Points for one second. Zero means that everything fits.
    @State private var scale = 0.0
    /// Seconds the chosen cues are being moved by, and the one under the pointer.
    @State private var drag: (id: UUID, by: Double)?
    @State private var wave: [Float] = []
    @State private var width = 900.0
    @State private var scroll = StripScroll()
    private static let lane = 44.0, ruler = 26.0
    static let height = ruler + lane * 3 + 30
    private var fitting: Double { width / player.span }
    private var points: Double { max(scale, fitting) }

    var body: some View {
        HStack(alignment: .top, spacing: 0) {
            VStack(alignment: .leading, spacing: 0) {
                Color.clear.frame(height: Self.ruler)
                ForEach(["Slides", "Actions", "Sound"], id: \.self) { Text($0).font(DS.small).foregroundStyle(DS.ink3).frame(height: Self.lane) }
                HStack(spacing: 0) {
                    IconButton("minus.magnifyingglass", "Show more time (⌘−)", size: 26) { zoom(1 / 1.6) }.keyboardShortcut("-").disabled(scale == 0)
                    IconButton("plus.magnifyingglass", "Show more detail (⌘+)", size: 26) { zoom(1.6) }.keyboardShortcut("=").disabled(points >= StripMath.largest)
                }.offset(x: -7).frame(height: 28)
            }.padding(.leading, DS.Space.l).frame(width: 84, alignment: .leading)
            tracks.padding(.trailing, DS.Space.l)
        }.frame(height: Self.height).onChange(of: timeline.id) { scale = 0; drag = nil }
            .task(id: timeline.audio?.path) { wave = await timeline.audio.map { a in Task.detached(priority: .utility) { Waveform.peaks(URL(fileURLWithPath: a.path), count: 4000) } }?.value ?? [] }
    }
    private func zoom(_ by: Double) {
        let old = points, seen = scroll.visible; scale = StripMath.zoomed(old, by: by, fitting: fitting); let new = points
        if let seen { DispatchQueue.main.async { scroll.begin(at: StripMath.keepingMiddle(of: seen, from: old, to: new)) } }
    }
    private var tracks: some View {
        GeometryReader { g in
            let k = points, all = max(g.size.width, player.span * k), slides = Slides(player.document)
            ScrollView(.horizontal) {
                ZStack(alignment: .topLeading) {
                    Ruler(points: k, width: all).frame(width: all, height: Self.ruler).contentShape(.rect).gesture(DragGesture(minimumDistance: 0).onChanged { player.seek($0.location.x / k) })
                    Group { ForEach(0..<3, id: \.self) { i in RoundedRectangle(cornerRadius: DS.Radius.s).fill(DS.well).frame(width: all, height: Self.lane - 4).offset(y: Self.ruler + Self.lane * Double(i) + 2) } }.onTapGesture { choice.clear(); takeKeys() }
                    WaveformView(samples: wave).frame(width: max(1, (timeline.audioLength ?? 0) * k), height: Self.lane).offset(y: Self.ruler + Self.lane * 2)
                    ForEach(timeline.cues) { c in block(c, slides, k).offset(x: moved(c) * k, y: Self.ruler + (c.isSlide ? 0 : Self.lane) + 4) }
                    PlayheadLine(head: player.head, points: k, height: Self.ruler + Self.lane * 3 - 12, scroll: scroll)
                    if let drag, let c = timeline.cues.first(where: { $0.id == drag.id }) { TimeTag(time: moved(c)).offset(x: moved(c) * k) }
                }.frame(width: all, height: Self.ruler + Self.lane * 3, alignment: .topLeading).scrolled(by: scroll)
            }.onAppear { width = g.size.width }.onChange(of: g.size.width) { width = g.size.width }
        }
    }
    /// Seconds the chosen cues move by: none of them goes before the beginning.
    private func shift(_ v: DragGesture.Value, _ k: Double) -> Double { max(-(timeline.cues.filter { choice.contains($0.id) }.map(\.time).min() ?? 0), v.translation.width / k) }
    /// Where a cue is while it is dragged.
    private func moved(_ c: TimelineCue) -> Double { max(0, c.time + (choice.contains(c.id) ? drag?.by ?? 0 : 0)) }
    private func block(_ c: TimelineCue, _ slides: Slides, _ k: Double) -> some View {
        let next = timeline.cues.first { $0.isSlide == c.isSlide && $0.time > c.time }?.time ?? max(timeline.end, c.time + 2), face = slides.face(c), words = player.title(c), on = choice.contains(c.id), shape = RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous)
        return HStack(spacing: DS.Space.s) {
            Rectangle().fill(face?.color ?? DS.ink4).frame(width: 3)
            if !c.isSlide { Image(systemName: c.command.symbol).foregroundStyle(DS.ink3) }
            Text(face?.title ?? words).lineLimit(1)
            Spacer(minLength: 0)
        }.font(DS.caption).frame(width: max(12, min(c.isSlide ? .infinity : 170, (next - c.time) * k - 2)), height: Self.lane - 8).background(on ? DS.pressed : DS.raised).clipShape(shape)
            .overlay { if on { shape.strokeBorder(.white, lineWidth: 1.5) } }
            .contentShape(.rect).help("\(TimeText.write(c.time)): \(words)").accessibilityLabel("\(TimeText.write(c.time)), \(words)").accessibilityAddTraits(on ? .isSelected : [])
            .onTapGesture { choice.click(c.id, in: timeline.cues.map(\.id)); takeKeys() }
            .gesture(DragGesture(minimumDistance: 3, coordinateSpace: .global).onChanged { v in // not its own space, which moves along
                if !choice.contains(c.id) { choice.choose(c.id) }
                drag = (c.id, shift(v, k))
            }.onEnded { v in drag = nil; player.move(choice.ids, by: shift(v, k)); takeKeys() })
            .contextMenu { CueMenu(player: player, cue: c, choice: $choice) }
    }
    /// The slides of the presentation as they run now, looked up once for all cues.
    private struct Slides {
        let all: [(group: ProGroup, cue: ProCue)]
        @MainActor init(_ d: PresentationDocument?) { all = d?.sequence() ?? [] }
        func face(_ c: TimelineCue) -> (title: String, color: Color)? {
            guard case .slide(_, let id) = c.command, let i = c.position.flatMap({ all.indices.contains($0) && all[$0].cue.id == id ? $0 : nil }) ?? all.firstIndex(where: { $0.cue.id == id }) else { return nil }
            return ("\(i + 1) \(all[i].group.name)", all[i].group.color.map { Color(red: $0.r, green: $0.g, blue: $0.b) } ?? DS.ink4)
        }
    }
}
/// What can be done with a cue, on the strip and in the list.
struct CueMenu: View {
    let player: TimelinePlayer, cue: TimelineCue
    @Binding var choice: CueChoice
    var body: some View {
        Button("Play from here") { player.seek(cue.time); player.play() }
        Button(choice.contains(cue.id) && choice.count > 1 ? "Delete \(choice.count) cues" : "Delete") { let ids = choice.contains(cue.id) ? choice.ids : [cue.id]; choice.clear(); player.delete(ids) }
    }
}
extension CueChoice {
    /// A click with the keys that are held down.
    @MainActor mutating func click(_ id: UUID, in all: [UUID]) { let keys = NSEvent.modifierFlags; if keys.contains(.command) { toggle(id) } else if keys.contains(.shift) { extend(to: id, in: all) } else { choose(id) } }
}
/// Only this moves while the timeline plays.
private struct PlayheadLine: View {
    @ObservedObject var head: Playhead
    let points: Double, height: Double, scroll: StripScroll
    var body: some View {
        Rectangle().fill(.white).frame(width: 1.5, height: height).offset(x: head.position * points - 0.75, y: 12).allowsHitTesting(false).accessibilityHidden(true)
            .onChange(of: head.position) { was, now in scroll.follow(now * points, from: was * points) }
            .onChange(of: head.jumps) { scroll.follow(head.position * points, from: nil) }
    }
}
/// The time a cue lands on, while it is dragged.
private struct TimeTag: View {
    let time: Double
    var body: some View { Text(TimeText.write(time)).font(DS.caption).monospacedDigit().foregroundStyle(.black).fixedSize().padding(.horizontal, 6).frame(height: 18).background(.white, in: .rect(cornerRadius: 5, style: .continuous)).offset(y: 5).allowsHitTesting(false) }
}
private struct Ruler: View {
    let points: Double, width: Double
    var body: some View {
        Canvas { g, size in
            let step = [0.1, 0.5, 1, 5, 10, 30, 60, 300, 600, 1800, 3600].first { $0 * points >= 70 } ?? 3600
            for i in 0...Int(size.width / (step * points)) {
                let x = Double(i) * step * points, s = Double(i) * step, whole = Int(s.rounded())
                let label = step < 1 ? String(format: "%d:%04.1f", Int(s + 0.001) / 60, max(0, s - Double(Int(s + 0.001) / 60 * 60))) : whole >= 3600 ? String(format: "%d:%02d:%02d", whole / 3600, whole / 60 % 60, whole % 60) : String(format: "%d:%02d", whole / 60, whole % 60)
                g.fill(Path(CGRect(x: x, y: 16, width: 1, height: 8)), with: .color(DS.line2))
                if x + 40 < size.width || i == 0 { g.draw(Text(label).font(DS.caption).foregroundStyle(DS.ink3), at: CGPoint(x: x + 5, y: 12), anchor: .leading) }
            }
        }.accessibilityLabel("Time ruler")
    }
}
private struct WaveformView: View {
    let samples: [Float]
    var body: some View {
        Canvas { g, size in
            guard !samples.isEmpty else { return }
            var p = Path()
            for i in 0..<Int(size.width / 2) { let v = Double(samples[min(samples.count - 1, i * 2 * samples.count / max(1, Int(size.width)))]), h = max(1, v * (size.height - 14)); p.addRect(CGRect(x: Double(i) * 2, y: (size.height - h) / 2, width: 1.2, height: h)) }
            g.fill(p, with: .color(DS.line3))
        }.allowsHitTesting(false).accessibilityHidden(true)
    }
}
