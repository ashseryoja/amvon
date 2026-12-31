import AppKit
import SwiftUI
import Core
import ProFormat
import Render

/// The outputs of a screen as boxes that show what leaves them: part, corners and colours included.
struct OutputWall: View {
    let context: AppContext
    @ObservedObject var outputs: OutputController
    @Binding var screen: ScreenSpec
    @Binding var selected: Int
    let movesCorners: Bool
    var body: some View {
        GeometryReader { g in
            let r = screen.regions, f = Self.frames(screen, in: g.size)
            ForEach(r, id: \.index) { x in box(x.index, x.region, x.blend, alone: r.count == 1, draws: r.count <= 4).frame(width: f[x.index].width, height: f[x.index].height).offset(x: f[x.index].minX, y: f[x.index].minY).zIndex(x.index == selected ? 1 : 0) }
        }
    }
    private func box(_ n: Int, _ region: CGRect, _ blend: OutputPlan.Blend, alone: Bool, draws: Bool) -> some View {
        let t = screen.outputs[n], on = n == selected && !alone, shape = RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous), name = t.title(in: outputs.displays)
        let item = OutputPlan.Item(key: .init(screen: screen.id, output: n), place: .window, title: screen.name, isStage: screen.isStage, region: region, size: screen.size, blend: blend, target: t)
        return ZStack(alignment: .bottomLeading) {
            shape.fill(.black)
            if draws { SurfacePreview(context: context, item: item, pattern: outputs.patterns[screen.id]).allowsHitTesting(false) }
            Text(alone ? name : "\(n + 1). \(name)").font(DS.caption).foregroundStyle(DS.ink2).lineLimit(1).padding(.horizontal, DS.Space.m).frame(height: DS.Height.chip).background(.black.opacity(0.6), in: .capsule).padding(DS.Space.s).allowsHitTesting(false)
        }.clipShape(shape).overlay { shape.strokeBorder(on ? DS.ink : DS.line2, lineWidth: on ? 1.5 : 1).allowsHitTesting(false) }.contentShape(.rect).simultaneousGesture(TapGesture().onEnded { selected = n })
            .overlay { if movesCorners, n == selected, t.cornersEnabled { CornerHandles(corners: Binding(get: { screen.outputs[n].corners }, set: { screen.outputs[n].corners = $0 })) } }
            .accessibilityElement(children: .contain).accessibilityLabel("Output \(n + 1), \(name)").accessibilityAddTraits(on ? [.isButton, .isSelected] : .isButton).accessibilityAction { selected = n }
    }
    /// Copies stand side by side, parts of one picture where they belong in it.
    static func frames(_ s: ScreenSpec, in room: CGSize) -> [CGRect] {
        let r = s.regions, gap = 8.0, a = s.size.width / max(s.size.height, 1)
        func fit(_ w: Double, _ h: Double) -> CGSize { let k = min(w / a, h); return CGSize(width: max(k * a, 1), height: max(k, 1)) }
        if s.arrangement == .mirror, r.count > 1 {
            let n = r.count, best = (1...n).map { c -> (Int, CGSize) in let rows = (n + c - 1) / c; return (c, fit((room.width - Double(c - 1) * gap) / Double(c), (room.height - Double(rows - 1) * gap) / Double(rows))) }.max { $0.1.width < $1.1.width }!
            let c = best.0, b = best.1, rows = (n + c - 1) / c, left = (room.width - Double(c) * b.width - Double(c - 1) * gap) / 2, top = (room.height - Double(rows) * b.height - Double(rows - 1) * gap) / 2
            return (0..<n).map { CGRect(x: left + Double($0 % c) * (b.width + gap), y: top + Double($0 / c) * (b.height + gap), width: b.width, height: b.height) }
        }
        let w = fit(room.width, room.height), left = (room.width - w.width) / 2, top = (room.height - w.height) / 2, space = s.arrangement == .single ? 0.0 : 2
        return r.map { CGRect(x: left + $0.region.minX * w.width, y: top + $0.region.minY * w.height, width: max($0.region.width * w.width - space, 1), height: max($0.region.height * w.height - space, 1)) }
    }
}

/// Four corners to drag. They lie over everything, the name of the output included, and a corner starts from where it is, wherever it is grabbed.
private struct CornerHandles: View {
    @Binding var corners: [ProSize]
    @State private var start: (at: CGPoint, corners: [ProSize])?
    var body: some View {
        GeometryReader { g in
            let p = CornerMath.points(corners, in: g.size)
            Path { $0.addLines(p); $0.closeSubpath() }.stroke(DS.line3, lineWidth: 1).allowsHitTesting(false)
            ForEach(0..<4, id: \.self) { n in
                BoxHandle(size: 14).padding(8).contentShape(.circle).position(p[n])
                    .gesture(DragGesture(minimumDistance: 2, coordinateSpace: .global).onChanged { v in
                        // A drag that was cut short never ends, so a new starting point means a new drag.
                        let from = start.flatMap { $0.at == v.startLocation ? $0.corners : nil } ?? corners; start = (v.startLocation, from)
                        corners = CornerMath.moved(from, n, by: v.translation, in: g.size, snap: NSEvent.modifierFlags.contains(.command) ? 0 : 5)
                    }.onEnded { _ in start = nil })
                    .help(CornersTab.names[n] + " corner").accessibilityLabel(CornersTab.names[n] + " corner")
            }
        }
    }
}
/// The corners of an output, clockwise from the top left one, as offsets from the straight picture in parts of its size.
enum CornerMath {
    static let straight = Array(repeating: ProSize(0, 0), count: 4)
    static func isRight(_ n: Int) -> Bool { n == 1 || n == 2 }
    static func isLow(_ n: Int) -> Bool { n > 1 }
    private static func all(_ c: [ProSize]) -> [ProSize] { c.count == 4 ? c : straight }
    static func points(_ c: [ProSize], in s: CGSize) -> [CGPoint] { all(c).enumerated().map { n, o in CGPoint(x: ((isRight(n) ? 1 : 0) + o.width) * s.width, y: ((isLow(n) ? 1 : 0) + o.height) * s.height) } }
    /// Each corner stays in its own quarter, so the picture can never fold over. Within `snap` points of the straight edge it holds on to it.
    static func moved(_ c: [ProSize], _ n: Int, by d: CGSize, in s: CGSize, snap: Double) -> [ProSize] {
        func one(_ from: Double, _ by: Double, _ length: Double, _ isFar: Bool) -> Double {
            let v = from + by / max(length, 1); if abs(v * length) <= snap { return 0 }
            return isFar ? min(max(v, -0.45), 0) : min(max(v, 0), 0.45)
        }
        var c = all(c); c[n] = ProSize(one(c[n].width, d.width, s.width, isRight(n)), one(c[n].height, d.height, s.height, isLow(n))); return c
    }
}

/// One output, drawn the way its window draws it.
struct SurfacePreview: NSViewRepresentable {
    let context: AppContext, item: OutputPlan.Item, pattern: TestPattern?
    func makeNSView(context c: Context) -> LiveOutputView { LiveOutputView(context: context, item: item) }
    func updateNSView(_ v: LiveOutputView, context c: Context) { v.update(item); if v.pattern != pattern { v.pattern = pattern } }
}
