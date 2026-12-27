import AppKit
import Metal
import QuartzCore
import Core
import Render

/// A window showing one output. The controller only knows this much, so tests can stand in for real windows.
@MainActor protocol OutputPresenting: AnyObject {
    func update(_ item: OutputPlan.Item)
    func show(_ pattern: TestPattern?)
    func close()
}
@MainActor protocol OutputPresenter: AnyObject {
    /// `closed` runs when the user closes a plain window; `key` receives keys typed while the output is in front.
    func present(_ item: OutputPlan.Item, context: AppContext, closed: @escaping () -> Void, key: @escaping (NSEvent) -> Bool) -> any OutputPresenting
}

@MainActor final class SystemPresenter: OutputPresenter {
    private let signals: SignalStates
    init(_ s: SignalStates) { signals = s }
    func present(_ item: OutputPlan.Item, context: AppContext, closed: @escaping () -> Void, key: @escaping (NSEvent) -> Bool) -> any OutputPresenting {
        item.place == .ndi ? SignalOutput(item, context: context, states: signals) : OutputWindowController(item, context: context, closed: closed, key: key)
    }
}

final class OutputWindow: NSWindow {
    var onKey: (NSEvent) -> Bool = { _ in false }
    override var canBecomeKey: Bool { true }
    override var canBecomeMain: Bool { false }
    override func keyDown(with e: NSEvent) { if !onKey(e) { super.keyDown(with: e) } }
    override func cancelOperation(_ sender: Any?) {} // Escape arrives through keyDown
    /// AppKit would push a borderless window below the menu bar.
    override func constrainFrameRect(_ r: NSRect, to s: NSScreen?) -> NSRect { styleMask.contains(.titled) ? super.constrainFrameRect(r, to: s) : r }
}

@MainActor final class OutputWindowController: NSObject, OutputPresenting, NSWindowDelegate {
    let window: OutputWindow
    private let context: AppContext, closed: () -> Void
    private var view: NSView & OutputHosting
    private var item: OutputPlan.Item

    init(_ item: OutputPlan.Item, context: AppContext, closed: @escaping () -> Void, key: @escaping (NSEvent) -> Bool) {
        self.item = item; self.context = context; self.closed = closed
        view = Self.host(item, context)
        switch item.place {
        case .display(_, let frame):
            window = OutputWindow(contentRect: frame, styleMask: .borderless, backing: .buffered, defer: false)
            window.level = .screenSaver // above the menu bar, the Dock and notifications
            window.collectionBehavior = [.canJoinAllSpaces, .stationary, .fullScreenAuxiliary, .ignoresCycle]
            window.isMovable = false
        case .window, .ndi:
            let w = 960.0
            window = OutputWindow(contentRect: CGRect(x: 0, y: 0, width: w, height: (w / item.aspect).rounded()), styleMask: [.titled, .closable, .resizable, .miniaturizable], backing: .buffered, defer: false)
            window.titlebarAppearsTransparent = true; window.appearance = NSAppearance(named: .darkAqua)
            window.collectionBehavior = [.fullScreenPrimary]; window.contentMinSize = CGSize(width: 160, height: 90)
        }
        super.init()
        window.title = item.title; window.backgroundColor = .black; window.isOpaque = true; window.hasShadow = item.place == .window
        window.isReleasedWhenClosed = false; window.hidesOnDeactivate = false; window.animationBehavior = .none; window.isExcludedFromWindowsMenu = item.place != .window
        window.onKey = key; window.delegate = self
        window.contentView = view
        if item.place == .window {
            window.contentAspectRatio = CGSize(width: item.aspect * 1000, height: 1000)
            if !window.setFrameUsingName(autosave) { window.center() }
            window.setFrameAutosaveName(autosave)
        }
        order()
    }
    private var autosave: String { "Output \(item.key.screen.uuidString) \(item.key.output)" }
    private static func host(_ i: OutputPlan.Item, _ c: AppContext) -> NSView & OutputHosting { i.target.delayFrames > 0 ? DelayedOutputView(context: c, item: i) ?? LiveOutputView(context: c, item: i) : LiveOutputView(context: c, item: i) }
    private func order() {
        guard case .display(let d, let frame) = item.place else { window.orderFrontRegardless(); return }
        window.setFrame(frame, display: true)
        window.orderFrontRegardless()
        // When an output covers the operator's display, Escape must work without a click.
        if NSApp.windows.contains(where: { !($0 is OutputWindow) && $0.isVisible && $0.screen?.frame == d.frame }) { window.makeKey() }
    }
    func update(_ new: OutputPlan.Item) {
        guard new != item else { return }
        let old = item; item = new
        if (old.target.delayFrames > 0) != (new.target.delayFrames > 0) { let p = view.pattern; view = Self.host(new, context); window.contentView = view; view.pattern = p } else { view.update(new) }
        window.title = new.title
        if new.place == .window { window.contentAspectRatio = CGSize(width: new.aspect * 1000, height: 1000) } else if new.place != old.place { order() }
    }
    func show(_ p: TestPattern?) { view.pattern = p }
    func close() { window.delegate = nil; window.orderOut(nil); window.contentView = nil; window.close() }
    func windowWillClose(_ n: Notification) { closed() }
}

@MainActor protocol OutputHosting: AnyObject {
    var pattern: TestPattern? { get set }
    func update(_ item: OutputPlan.Item)
}

/// Hides the pointer while it is over an output.
@MainActor class OutputCanvas: NSView {
    private var isHidingPointer = false
    private var inTitledWindow: Bool { window?.styleMask.contains(.titled) ?? true }
    override var acceptsFirstResponder: Bool { true }
    override func updateTrackingAreas() {
        super.updateTrackingAreas()
        trackingAreas.forEach(removeTrackingArea)
        addTrackingArea(NSTrackingArea(rect: bounds, options: [.mouseEnteredAndExited, .mouseMoved, .activeAlways, .inVisibleRect], owner: self))
    }
    override func mouseEntered(with e: NSEvent) { hidePointer(true) }
    override func mouseMoved(with e: NSEvent) { hidePointer(true) }
    override func mouseExited(with e: NSEvent) { hidePointer(false) }
    private func hidePointer(_ on: Bool) {
        let on = on && !inTitledWindow
        guard on != isHidingPointer else { return }
        isHidingPointer = on
        if on { NSCursor.hide() } else { NSCursor.unhide() } // the system counts these, so each hide needs its unhide
    }
    override func viewWillMove(toWindow w: NSWindow?) { super.viewWillMove(toWindow: w); if w == nil { hidePointer(false) } }
}

/// The usual case: the window server shows the layers directly.
@MainActor final class LiveOutputView: OutputCanvas, OutputHosting {
    private let surface: OutputSurface
    var pattern: TestPattern? { didSet { surface.show(pattern) } }
    init(context: AppContext, item: OutputPlan.Item) {
        surface = OutputSurface(context: context, item: item)
        super.init(frame: CGRect(x: 0, y: 0, width: 320, height: 180))
        layerUsesCoreImageFilters = surface.needsFilters
        layer = surface.root; wantsLayer = true
    }
    required init?(coder: NSCoder) { fatalError("not used") }
    func update(_ i: OutputPlan.Item) { surface.update(i); layerUsesCoreImageFilters = surface.needsFilters; surface.show(pattern) }
    private func resize() { surface.resize(to: bounds.size, scale: Double(window?.backingScaleFactor ?? 2)) }
    override func layout() { super.layout(); resize() }
    override func setFrameSize(_ s: NSSize) { super.setFrameSize(s); resize() }
    override func viewDidMoveToWindow() { super.viewDidMoveToWindow(); if window != nil { resize() } }
    override func viewDidChangeBackingProperties() { super.viewDidChangeBackingProperties(); resize() }
}

/// Textures passed round in a ring: each frame goes into the slot of the oldest one, which has just been shown.
struct DelayLine<Slot> {
    private let slots: [Slot], delay: Int
    private var count = 0
    init(delay: Int, make: () -> Slot?) { self.delay = delay; slots = (0...max(1, delay)).compactMap { _ in make() } }
    var isReady: Bool { slots.count == max(1, delay) + 1 }
    /// Draws the new frame and returns the one drawn `delay` frames ago; nil until there is one.
    mutating func pass(_ draw: (Slot) -> Void) -> Slot? {
        guard isReady else { return nil }
        draw(slots[count % slots.count]); count += 1
        return count >= slots.count ? slots[count % slots.count] : nil
    }
}

/// Shows everything a number of frames later, to match a slower display or a processor in the signal path.
/// Every frame is drawn into a texture and waits its turn in a ring.
@MainActor final class DelayedOutputView: OutputCanvas, OutputHosting {
    private let surface: OutputSurface, metal = CAMetalLayer()
    private var frames: FrameRenderer?, line: DelayLine<MTLTexture>?, delay: Int, link: CADisplayLink?
    var pattern: TestPattern? { didSet { surface.show(pattern) } }

    init?(context: AppContext, item: OutputPlan.Item) {
        guard MTLCreateSystemDefaultDevice() != nil else { return nil }
        surface = OutputSurface(context: context, item: item); delay = min(max(item.target.delayFrames, 1), 60)
        super.init(frame: CGRect(x: 0, y: 0, width: 320, height: 180))
        metal.pixelFormat = .bgra8Unorm; metal.framebufferOnly = false; metal.colorspace = CGColorSpace(name: CGColorSpace.sRGB); metal.isOpaque = true; metal.contentsGravity = .resize
        layer = metal; wantsLayer = true
    }
    required init?(coder: NSCoder) { fatalError("not used") }
    func update(_ i: OutputPlan.Item) { surface.update(i); delay = min(max(i.target.delayFrames, 1), 60); rebuild(); surface.show(pattern) }
    private var pixels: CGSize { let s = window?.backingScaleFactor ?? 1; return CGSize(width: (bounds.width * s).rounded(), height: (bounds.height * s).rounded()) }
    private func rebuild() {
        let size = pixels, scale = Double(window?.backingScaleFactor ?? 1)
        guard window != nil, size.width >= 1, size.height >= 1 else { return }
        surface.resize(to: bounds.size, scale: scale)
        frames = FrameRenderer(surface.root, size: size, scale: scale)
        guard let d = frames?.device else { return }
        metal.device = d; metal.drawableSize = size
        line = DelayLine(delay: delay) { FrameRenderer.texture(d, size) }
    }
    override func layout() { super.layout(); if frames?.size != pixels { rebuild() } }
    override func viewDidMoveToWindow() {
        super.viewDidMoveToWindow()
        link?.invalidate(); link = nil
        guard window != nil else { return }
        rebuild()
        link = displayLink(target: self, selector: #selector(tick)); link?.add(to: .main, forMode: .common)
    }
    @objc private func tick(_ l: CADisplayLink) {
        guard let frames, let old = line?.pass({ frames.render(at: l.targetTimestamp, into: $0) }) else { return }
        guard let next = metal.nextDrawable(), let b = frames.queue.makeCommandBuffer(), let e = b.makeBlitCommandEncoder() else { return }
        if old.width == next.texture.width, old.height == next.texture.height { e.copy(from: old, to: next.texture) }
        e.endEncoding(); b.present(next); b.commit()
    }
}
