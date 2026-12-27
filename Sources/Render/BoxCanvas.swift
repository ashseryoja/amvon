import SwiftUI
import ProFormat

/// A slide as the audience sees it, with boxes that can be moved and resized.
public struct BoxCanvas: View {
    @Binding var slide: ProSlide
    @Binding var selected: String?
    let isLive: Bool, picture: ProSlide?, width: Double
    @State private var start: (at: CGPoint, frame: ProRect)?
    /// `picture`: what to draw when the boxes only stand for it. `width`: how wide the canvas is drawn at most.
    public init(slide: Binding<ProSlide>, selected: Binding<String?>, isLive: Bool, picture: ProSlide? = nil, width: Double = 640) { _slide = slide; _selected = selected; self.isLive = isLive; self.picture = picture; self.width = width }
    public var body: some View {
        let size = slide.size
        GeometryReader { g in
            let k = g.size.width / max(size.width, 1)
            ZStack(alignment: .topLeading) {
                Color.clear.contentShape(.rect).onTapGesture { selected = nil }
                SlideThumbnail(picture ?? slide, width: width).allowsHitTesting(false)
                ForEach(slide.elements) { e in
                    let f = e.frame, on = e.id == selected
                    Rectangle().fill(.white.opacity(0.001)).overlay { Rectangle().strokeBorder(on ? .white : DS.line2, style: StrokeStyle(lineWidth: on ? 1.5 : 1, dash: on ? [] : [3, 3])) }
                        .overlay(alignment: .bottomTrailing) { if on { Circle().fill(.white).frame(width: 11, height: 11).offset(x: 5, y: 5).gesture(drag(e, k, resizes: true)).accessibilityLabel("Resize") } }
                        .frame(width: max(4, f.width * k), height: max(4, f.height * k)).rotationEffect(.degrees(e.rotation)).offset(x: f.x * k, y: f.y * k)
                        .onTapGesture { selected = e.id }
                        .gesture(drag(e, k, resizes: false))
                        .accessibilityElement(children: .ignore).accessibilityLabel(e.name).accessibilityAddTraits(on ? [.isButton, .isSelected] : .isButton).accessibilityAction { selected = e.id }
                }
            }
        }.aspectRatio(size.width / max(size.height, 1), contentMode: .fit).dsCard(live: isLive)
    }
    private func drag(_ e: ProElement, _ k: Double, resizes: Bool) -> some Gesture {
        DragGesture(minimumDistance: 2, coordinateSpace: .global).onChanged { v in
            selected = e.id
            // A drag that was cut short never ends, so a new starting point means a new drag.
            let from = start.flatMap { $0.at == v.startLocation ? $0.frame : nil } ?? e.frame; start = (v.startLocation, from)
            guard let i = slide.elements.firstIndex(where: { $0.id == e.id }) else { return }
            slide.elements[i].frame = Self.dragged(from, by: CGSize(width: v.translation.width / k, height: v.translation.height / k), resizes: resizes, on: slide.size)
        }.onEnded { _ in start = nil }
    }
    /// Where a drag leaves an element, in whole points of the slide. Edges and the centre of the screen pull a little.
    public static func dragged(_ f: ProRect, by d: CGSize, resizes: Bool, on s: ProSize) -> ProRect {
        func snap(_ v: Double, _ length: Double, _ full: Double) -> Double { [0, (full - length) / 2, full - length].first { abs($0 - v) < full * 0.01 } ?? v }
        if resizes { return ProRect(f.x, f.y, max(20, f.width + d.width).rounded(), max(20, f.height + d.height).rounded()) }
        return ProRect(snap(f.x + d.width, f.width, s.width).rounded(), snap(f.y + d.height, f.height, s.height).rounded(), f.width, f.height)
    }
}
