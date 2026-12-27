import AppKit
import Combine
import Core
import ProFormat
import Render
import SwiftUI

/// One slide with nothing around it. A click on words starts typing in them; nothing can be moved or restyled here.
final class QuickView: NSView {
    let editor: SlideEditor
    var close: () -> Void = {}
    private let typingHost = TypingHost()
    private var bag: Set<AnyCancellable> = []
    private var picture: (slide: ProSlide, size: CGSize, typing: String?, image: CGImage)?
    private var hovered: String? { didSet { if hovered != oldValue { needsDisplay = true } } }

    init(_ e: SlideEditor) {
        editor = e
        super.init(frame: CGRect(x: 0, y: 0, width: 480, height: 270))
        wantsLayer = true; clipsToBounds = true
        e.objectWillChange.receive(on: DispatchQueue.main).sink { [weak self] in self?.refresh() }.store(in: &bag)
        addTrackingArea(NSTrackingArea(rect: .zero, options: [.inVisibleRect, .activeInActiveApp, .mouseMoved, .mouseEnteredAndExited], owner: self))
        setAccessibilityElement(true); setAccessibilityRole(.group); setAccessibilityLabel("Words of the slide")
    }
    required init?(coder: NSCoder) { nil }
    override var isFlipped: Bool { true }
    override var acceptsFirstResponder: Bool { true }
    override func acceptsFirstMouse(for e: NSEvent?) -> Bool { true }
    /// The window is dragged by its bar. A drag over the slide selects letters.
    override var mouseDownCanMoveWindow: Bool { false }
    override func setFrameSize(_ s: NSSize) { super.setFrameSize(s); refresh() }
    private func refresh() { layoutTyping(); needsDisplay = true }

    private var scale: Double { bounds.width / max(1, editor.slide.size.width) }
    func toView(_ p: CGPoint) -> CGPoint { CGPoint(x: p.x * scale, y: p.y * scale) }
    private func toSlide(_ p: CGPoint) -> CGPoint { CGPoint(x: p.x / scale, y: p.y / scale) }

    // MARK: Typing
    private func layoutTyping() {
        guard let t = editor.typing, let e = editor.slide.element(t.id) else { typingHost.removeFromSuperview(); return }
        typingHost.show(t, of: e, in: self, scale: scale, at: toView) { [weak self] in self?.refresh() }
    }
    /// The box a click means. Words under the pointer come first, then the box around them: boxes may lie over each other.
    func hit(_ v: CGPoint) -> ProElement? {
        let p = toSlide(v), near = 6 / scale, ids = Set(editor.slide.wordBoxes.map(\.id)), list = editor.elements.reversed().filter { ids.contains($0.id) }
        return list.first { e in let q = p.applying(e.placed.inverted()); return TextLayout(e).lines().contains { $0.insetBy(dx: -near, dy: -near).contains(q) } } ?? list.first { $0.covers(p, tolerance: 0) }
    }
    /// Starts typing in a box, with the caret where the click was, or after the last letter.
    func begin(_ id: String, at v: CGPoint? = nil) {
        editor.beginTyping(id)
        guard let t = editor.typing, t.id == id else { return }
        t.onCommand = { [weak self] in self?.take($0) ?? false }
        layoutTyping(); window?.makeFirstResponder(t.view)
        if let v { t.view.setSelectedRange(NSRange(location: t.view.characterIndexForInsertion(at: t.view.convert(v, from: self)), length: 0)) }
        needsDisplay = true
    }
    /// The next box, from top to bottom and around.
    func move(_ d: Int) {
        let list = editor.slide.wordBoxes; guard !list.isEmpty else { return }
        begin(list[list.firstIndex { $0.id == editor.typing?.id }.map { ($0 + d + list.count) % list.count } ?? (d > 0 ? 0 : list.count - 1)].id)
    }
    private func take(_ s: Selector) -> Bool {
        switch s {
        case #selector(cancelOperation(_:)): close()
        case #selector(insertTab(_:)): move(1)
        case #selector(insertBacktab(_:)): move(-1)
        default: return false
        }
        return true
    }
    override func keyDown(with e: NSEvent) {
        switch e.keyCode {
        case 53: close()
        case 48: move(e.modifierFlags.contains(.shift) ? -1 : 1)
        case 36, 76: move(1)
        default: super.keyDown(with: e)
        }
    }

    // MARK: Pointer
    @discardableResult func click(_ v: CGPoint) -> Bool {
        guard let e = hit(v) else { editor.endTyping(); window?.makeFirstResponder(self); needsDisplay = true; return false }
        begin(e.id, at: v); return true
    }
    override func mouseDown(with e: NSEvent) {
        // The same press goes on in the text: dragging selects letters, a second click a word.
        if click(convert(e.locationInWindow, from: nil)) { editor.typing?.view.mouseDown(with: e) }
    }
    override func mouseMoved(with e: NSEvent) {
        let over = hit(convert(e.locationInWindow, from: nil))
        hovered = over?.id; (over == nil ? NSCursor.arrow : .iBeam).set()
    }
    override func mouseExited(with e: NSEvent) { hovered = nil; NSCursor.arrow.set() }

    // MARK: Drawing
    private func slidePicture() -> CGImage? {
        let id = editor.typing?.id, s = editor.slide
        if let p = picture, p.slide == s, p.size == bounds.size, p.typing == id { return p.image }
        let k = window?.backingScaleFactor ?? 2, px = CGSize(width: (bounds.width * k).rounded(), height: (bounds.height * k).rounded())
        guard px.width >= 1, px.height >= 1, let ctx = CGContext(data: nil, width: Int(px.width), height: Int(px.height), bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return nil }
        drawSlide(s, without: id, ctx, px, editor.context)
        guard let i = ctx.makeImage() else { return nil }
        picture = (s, bounds.size, id, i); return i
    }
    override func draw(_ dirty: NSRect) {
        guard let ctx = NSGraphicsContext.current?.cgContext else { return }
        if !editor.slide.drawsBackground { checker(bounds, ctx) }
        if let i = slidePicture() { ctx.saveGState(); ctx.translateBy(x: 0, y: bounds.maxY); ctx.scaleBy(x: 1, y: -1); ctx.draw(i, in: bounds); ctx.restoreGState() }
        func frame(_ id: String?) -> CGPath? {
            guard let e = id.flatMap(editor.slide.element) else { return nil }
            var t = e.placed.concatenating(CGAffineTransform(scaleX: scale, y: scale)); return CGPath(rect: e.rect, transform: &t)
        }
        let typed = editor.typing?.id
        if hovered != typed, let p = frame(hovered) { ctx.saveGState(); ctx.setAlpha(0.45); outline(p, ctx); ctx.restoreGState() }
        if let p = frame(typed) { outline(p, ctx) }
    }
}

/// The small window over the slides in which the words of one slide are fixed. It stays on its slide while the show goes on around it.
@MainActor final class QuickEdit: NSObject, NSWindowDelegate {
    final class Panel: NSPanel {
        override var canBecomeKey: Bool { true }
        override func performClose(_ s: Any?) { (delegate as? QuickEdit)?.close() }
        override func validateMenuItem(_ i: NSMenuItem) -> Bool { i.action == #selector(performClose(_:)) || super.validateMenuItem(i) }
    }
    /// A click on a button counts, also when the slides have the keys.
    private final class Face: NSHostingView<QuickEditFace> { override func acceptsFirstMouse(for e: NSEvent?) -> Bool { true } }
    private(set) var panel: Panel?
    private(set) var view: QuickView?
    private var bag: Set<AnyCancellable> = []
    private weak var document: PresentationDocument?
    static let edge = DS.Space.m, head = 38.0

    /// Where the window goes: its slide lies over `place`, larger, and the whole of it stays inside `room`. Returns the window and the slide in it.
    static func layout(over place: CGRect, slide s: ProSize, room: CGRect) -> (frame: CGRect, slide: CGSize) {
        let ratio = max(0.05, s.height / max(1, s.width)), most = min(room.width - 2 * edge, (room.height - head - edge) / ratio)
        let w = max(120, min(max(place.width * 1.4, 480), most)).rounded(), h = (w * ratio).rounded()
        var f = CGRect(x: place.minX - edge, y: place.maxY + head - (h + head + edge), width: w + 2 * edge, height: h + head + edge)
        f.origin.x = max(room.minX, min(f.minX, room.maxX - f.width)); f.origin.y = max(room.minY, min(f.minY, room.maxY - f.height))
        return (f, CGSize(width: w, height: h))
    }

    func open(_ cue: String, _ doc: PresentationDocument, over place: CGRect, within room: CGRect, in window: NSWindow, _ c: AppContext) {
        if let panel, view?.editor.slideID == cue, document === doc { panel.makeKeyAndOrderFront(nil); return }
        close()
        let editor = SlideEditor(c, DocumentHost(doc), slide: cue), seq = doc.sequence()
        guard editor.slideID == cue, let n = seq.firstIndex(where: { $0.cue.id == cue }) else { return }
        let v = QuickView(editor), screen = window.screen.map(\.visibleFrame).flatMap { $0.intersects(window.frame) ? $0 : nil } ?? window.frame
        // Up and down it may lie over the bars. Where the slides have too little room, the whole window is taken, then the screen.
        let choice = [CGRect(x: room.minX, y: window.frame.minY, width: room.width, height: window.frame.height), window.frame].map { $0.intersection(screen) }
        let at = Self.layout(over: place, slide: editor.slide.size, room: choice.first { $0.width >= 380 && $0.height >= 320 } ?? screen)
        let p = Panel(contentRect: at.frame, styleMask: [.borderless], backing: .buffered, defer: false)
        p.title = "Quick edit"; p.isOpaque = false; p.backgroundColor = .clear; p.hasShadow = true; p.isReleasedWhenClosed = false; p.hidesOnDeactivate = false; p.isMovableByWindowBackground = true
        p.appearance = NSAppearance(named: .darkAqua); p.delegate = self
        let group = seq[n].group.name
        p.contentView = Face(rootView: QuickEditFace(title: "Slide \(n + 1)" + (group.isEmpty ? "" : " · \(group)"), view: v, size: at.slide) { [weak self] in self?.close() })
        p.setFrame(at.frame, display: false)
        v.close = { [weak self] in self?.close() }
        panel = p; view = v; document = doc
        window.addChildWindow(p, ordered: .above); p.makeKeyAndOrderFront(nil)
        // The slide has to stand in the window before its words can take the keys.
        p.contentView?.layoutSubtreeIfNeeded()
        if let first = editor.slide.wordBoxes.first { v.begin(first.id) }
        follow(cue, doc, window, c)
    }
    /// Another song, another mode or the end of the slide end the window too. What was typed is kept.
    private func follow(_ cue: String, _ doc: PresentationDocument, _ window: NSWindow, _ c: AppContext) {
        let queue = DispatchQueue.main
        c.documents.$current.dropFirst().receive(on: queue).sink { [weak self, weak doc] in if $0 !== doc { self?.close() } }.store(in: &bag)
        c.ui.$mode.dropFirst().receive(on: queue).sink { [weak self] in if $0 != "show" { self?.close() } }.store(in: &bag)
        doc.$content.dropFirst().receive(on: queue).sink { [weak self] in if $0.cue(cue)?.slide == nil { self?.close() } }.store(in: &bag)
        NotificationCenter.default.publisher(for: NSWindow.willCloseNotification, object: window).sink { [weak self] _ in MainActor.assumeIsolated { self?.close() } }.store(in: &bag)
    }
    func close() {
        guard let p = panel, let v = view else { return }
        panel = nil; view = nil; bag = []
        v.editor.endTyping(); v.editor.flush()
        let parent = p.parent, hadKeys = p.isKeyWindow
        parent?.removeChildWindow(p); p.orderOut(nil); p.contentView = nil
        // The keys go back to the slides, so Space shows the next one again.
        if hadKeys { parent?.makeKey() }
    }
    func windowWillReturnUndoManager(_ w: NSWindow) -> UndoManager? { document?.undo }
}

struct QuickEditFace: View {
    let title: String, view: QuickView, size: CGSize, close: () -> Void
    var body: some View {
        VStack(spacing: 0) {
            HStack(spacing: DS.Space.xs) {
                IconButton("xmark", "Close and keep the changes (Esc)", action: close)
                Text(title).font(DS.small).foregroundStyle(DS.ink2).lineLimit(1)
                Spacer(minLength: 0)
            }.padding(.horizontal, DS.Space.xs).frame(height: QuickEdit.head)
            Held(view: view).frame(width: size.width, height: size.height).clipShape(.rect(cornerRadius: DS.Radius.s, style: .continuous))
                .overlay { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(DS.line2).allowsHitTesting(false) }
                .padding([.horizontal, .bottom], QuickEdit.edge)
        }.dsPanel().tint(.white).foregroundStyle(DS.ink).font(DS.body).preferredColorScheme(.dark)
    }
    private struct Held: NSViewRepresentable {
        let view: QuickView
        func makeNSView(context: Context) -> QuickView { view }
        func updateNSView(_ v: QuickView, context: Context) {}
    }
}
