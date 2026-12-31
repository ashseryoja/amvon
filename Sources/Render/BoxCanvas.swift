import AppKit
import ProFormat
import SwiftUI

/// Boxes over a picture that can be chosen, moved and resized with the mouse or the arrow keys. While one is dragged, lines show what it is in line with.
/// ⌘ switches the lines off for once, ⇧ keeps the proportions. Tab and ⇧Tab go through the boxes and then on, Escape lets go of the box.
public struct BoxCanvas<ID: Hashable, Picture: View>: View {
    public struct Item {
        var id: ID, name: String, frame: ProRect, turn: Double, note: String?
        /// `note`: drawn on the box while it has nothing to show. `turn`: in degrees.
        public init(id: ID, name: String, frame: ProRect, turn: Double = 0, note: String? = nil) { self.id = id; self.name = name; self.frame = frame; self.turn = turn; self.note = note }
    }
    let size: ProSize, items: [Item], picture: Picture
    @Binding var selected: ID?
    let change: (ID, ProRect) -> Void, remove: ((ID) -> Void)?
    @State private var start: (at: CGPoint, frame: ProRect)?
    @State private var lines: SnapLines?
    @FocusState private var focused: Bool
    /// `remove`: what ⌫ does; nil when boxes cannot be removed.
    public init(size: ProSize, items: [Item], selected: Binding<ID?>, change: @escaping (ID, ProRect) -> Void, remove: ((ID) -> Void)? = nil, @ViewBuilder picture: () -> Picture) {
        self.size = size; self.items = items; _selected = selected; self.change = change; self.remove = remove; self.picture = picture()
    }
    public var body: some View {
        GeometryReader { g in
            let k = g.size.width / max(size.width, 1)
            ZStack(alignment: .topLeading) {
                picture.allowsHitTesting(false)
                Color.clear.contentShape(.rect).onTapGesture { selected = nil; focused = true }
                ForEach(items, id: \.id) { i in box(i, k) }
                AlignmentLines(size: size, lines: lines)
                // Over all boxes, so that none of them covers a handle.
                if let i = items.first(where: { $0.id == selected }) { handles(i, k) }
            }.frame(width: g.size.width, height: g.size.height, alignment: .topLeading)
                // Handles at the edge stay whole, but a box that sticks out covers nothing around the canvas.
                .padding(BoxHandle.reach).contentShape(.rect).clipped().padding(-BoxHandle.reach)
        }.aspectRatio(size.width / max(size.height, 1), contentMode: .fit)
            .focusable().focusEffectDisabled().focused($focused)
            .onKeyPress(keys: [.leftArrow, .rightArrow, .upArrow, .downArrow]) { p in
                guard let i = items.first(where: { $0.id == selected }) else { return .ignored }
                let d = p.modifiers.contains(.shift) ? 10.0 : 1; var f = i.frame
                switch p.key { case .leftArrow: f.x -= d; case .rightArrow: f.x += d; case .upArrow: f.y -= d; default: f.y += d }
                change(i.id, f); return .handled
            }
            .onKeyPress(keys: [.delete, BoxHandle.backspace, .deleteForward]) { _ in guard let s = selected, let remove else { return .ignored }; selected = nil; remove(s); return .handled }
            .onKeyPress(.escape) { guard selected != nil else { return .ignored }; selected = nil; return .handled }
            .onKeyPress(keys: [.tab, BoxHandle.backTab]) { p in
                guard let n = BoxMath.next(selected, in: items.map(\.id), back: p.key == BoxHandle.backTab || p.modifiers.contains(.shift)) else { return .ignored }
                selected = n; return .handled
            }
    }
    private func room(_ i: Item, _ k: Double) -> CGSize { CGSize(width: max(6, i.frame.width * k), height: max(6, i.frame.height * k)) }
    private func box(_ i: Item, _ k: Double) -> some View {
        let on = i.id == selected, s = room(i, k)
        return ZStack {
            Rectangle().fill(.white.opacity(on ? 0.04 : 0.001))
            Rectangle().strokeBorder(on ? .white : DS.line2, style: StrokeStyle(lineWidth: on ? 1.5 : 1, dash: on ? [] : [3, 3]))
            if let n = i.note { Text(n).font(DS.small).foregroundStyle(on ? DS.ink2 : DS.ink3).lineLimit(1).minimumScaleFactor(0.7).padding(DS.Space.xs) }
        }.frame(width: s.width, height: s.height).contentShape(.rect)
            .gesture(drag(i, k) { BoxMath.moved($0, by: $1, along: $2, snap: $3) })
            .simultaneousGesture(TapGesture().onEnded { selected = i.id; focused = true })
            .rotationEffect(.degrees(i.turn)).offset(x: i.frame.x * k, y: i.frame.y * k)
            .accessibilityElement(children: .ignore).accessibilityLabel(i.name).accessibilityAddTraits(on ? [.isButton, .isSelected] : .isButton).accessibilityAction { selected = i.id }
    }
    private func handles(_ i: Item, _ k: Double) -> some View {
        let s = room(i, k)
        return ZStack { ForEach(0..<8, id: \.self) { n in handle(i, n, k).position(x: [0, 0.5, 1, 1, 1, 0.5, 0, 0][n] * s.width, y: [0, 0, 0, 0.5, 1, 1, 1, 0.5][n] * s.height) } }
            .frame(width: s.width, height: s.height).rotationEffect(.degrees(i.turn)).offset(x: i.frame.x * k, y: i.frame.y * k).accessibilityHidden(true)
    }
    private func handle(_ i: Item, _ n: Int, _ k: Double) -> some View {
        BoxHandle().padding(5).contentShape(.rect)
            .gesture(drag(i, k) { BoxMath.resized($0, handle: n, by: $1, along: $2, snap: $3, keepShape: NSEvent.modifierFlags.contains(.shift), turn: i.turn) })
    }
    private func drag(_ i: Item, _ k: Double, _ place: @escaping (ProRect, CGSize, Snapping, Double) -> (frame: ProRect, lines: SnapLines)) -> some Gesture {
        DragGesture(minimumDistance: 2, coordinateSpace: .global).onChanged { v in
            if selected != i.id { selected = i.id }
            focused = true
            // A drag that was cut short never ends, so a new starting point means a new drag.
            let from = start.flatMap { $0.at == v.startLocation ? $0.frame : nil } ?? i.frame; start = (v.startLocation, from)
            let all = Snapping(size: size, others: items.filter { $0.id != i.id && $0.turn == 0 }.map { CGRect(x: $0.frame.x, y: $0.frame.y, width: $0.frame.width, height: $0.frame.height) })
            let r = place(from, CGSize(width: v.translation.width / k, height: v.translation.height / k), all, NSEvent.modifierFlags.contains(.command) ? 0 : 6 / k)
            lines = r.lines; if r.frame != i.frame { change(i.id, r.frame) }
        }.onEnded { _ in start = nil; lines = nil }
    }
}

/// What a box, or a corner of a picture, is pulled by.
public struct BoxHandle: View {
    static let reach = 8.0
    /// What ⇧Tab and ⌫ send on a Mac; `.delete` is another character.
    static let backTab = KeyEquivalent("\u{19}"), backspace = KeyEquivalent("\u{7f}")
    let size: Double
    public init(size: Double = 10) { self.size = size }
    public var body: some View { Circle().fill(.white).overlay { Circle().strokeBorder(.black.opacity(0.5), lineWidth: 1) }.frame(width: size, height: size) }
}

/// A slide as the audience sees it, with its elements as boxes that can be moved and resized.
public struct SlideBoxes: View {
    @Binding var slide: ProSlide
    @Binding var selected: String?
    let isLive: Bool, picture: ProSlide?, width: Double, remove: ((String) -> Void)?
    /// `picture`: what to draw when the boxes only stand for it. `width`: how wide the canvas is drawn at most.
    public init(slide: Binding<ProSlide>, selected: Binding<String?>, isLive: Bool, picture: ProSlide? = nil, width: Double = 640, remove: ((String) -> Void)? = nil) { _slide = slide; _selected = selected; self.isLive = isLive; self.picture = picture; self.width = width; self.remove = remove }
    public var body: some View {
        BoxCanvas(size: slide.size, items: slide.elements.map { .init(id: $0.id, name: $0.name, frame: $0.frame, turn: $0.rotation) }, selected: $selected, change: { id, f in if let i = slide.elements.firstIndex(where: { $0.id == id }) { slide.elements[i].frame = f } }, remove: remove) {
            SlideThumbnail(picture ?? slide, width: width).dsCard(live: isLive)
        }
    }
}
