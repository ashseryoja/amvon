import AppKit
import SwiftUI
import Core
import ProFormat

/// Shows everything on air for one screen: an audience screen's layers, or a stage screen's layout.
/// Real outputs and on-screen previews use the same picture.
@MainActor public final class OutputView: NSView {
    let context: AppContext
    public var screenID: UUID { didSet { if screenID != oldValue { rebuild() } } }
    /// Shows an audience screen the way another Look would.
    public var look: LookSpec? { didSet { (picture as? OutputCompositor)?.look = look } }
    private var picture: any ScreenPicture

    public init(context: AppContext, screenID: UUID) {
        self.context = context; self.screenID = screenID
        picture = makePicture(context, screenID, root: CALayer())
        super.init(frame: CGRect(x: 0, y: 0, width: 320, height: 180))
        layer = picture.root; wantsLayer = true
        resize()
        refresh(animated: false)
    }
    required init?(coder: NSCoder) { fatalError("not used") }
    /// Draws at once. Changes on air do not need this: they are picked up by themselves and drawn in the background.
    public func refresh(animated: Bool = true) { picture.refresh(animated: animated) }
    private func rebuild() {
        let isStage = context.workspace.screens.items.first { $0.id == screenID }?.isStage ?? false
        if isStage == (picture is StageCompositor) { picture.screenID = screenID } else {
            picture = makePicture(context, screenID, root: CALayer())
            layer = picture.root
            (picture as? OutputCompositor)?.look = look
        }
        resize(); refresh(animated: false)
    }
    private func resize() { picture.resize(to: bounds.size, scale: Double(window?.backingScaleFactor ?? 2)) }
    public override func layout() { super.layout(); resize() }
    public override func setFrameSize(_ s: NSSize) { super.setFrameSize(s); resize() }
    public override func viewDidMoveToWindow() { super.viewDidMoveToWindow(); if window != nil { resize() } }
    public override func viewDidChangeBackingProperties() { super.viewDidChangeBackingProperties(); resize() }
}

/// What an output window or preview needs from an audience or stage picture.
@MainActor public protocol ScreenPicture: AnyObject {
    var root: CALayer { get }
    var screenID: UUID { get set }
    /// Leaves out the background, so the transparent parts can become a key signal.
    var isKey: Bool { get set }
    func resize(to size: CGSize, scale: Double)
    func refresh(animated: Bool)
}
extension OutputCompositor: ScreenPicture {}

/// The right kind of picture for a screen.
@MainActor public func makePicture(_ context: AppContext, _ screenID: UUID, root: CALayer = CALayer()) -> any ScreenPicture {
    context.workspace.screens.items.first { $0.id == screenID }?.isStage == true ? StageCompositor(context: context, screenID: screenID, root: root) : OutputCompositor(context: context, screenID: screenID, root: root)
}

public struct OutputPreview: NSViewRepresentable {
    let context: AppContext, screenID: UUID
    public init(_ context: AppContext, screenID: UUID) { self.context = context; self.screenID = screenID }
    public func makeNSView(context c: Context) -> OutputView { OutputView(context: context, screenID: screenID) }
    public func updateNSView(_ v: OutputView, context c: Context) { if v.screenID != screenID { v.screenID = screenID } }
}

private struct FinderKey: EnvironmentKey { static let defaultValue = MediaFinder() }
public extension EnvironmentValues {
    /// Where small pictures of slides look for media. Set once for every window.
    var mediaFinder: MediaFinder { get { self[FinderKey.self] } set { self[FinderKey.self] = newValue } }
}
/// A slide thumbnail, drawn off the main thread and kept until the slide changes.
public struct SlideThumbnail: View {
    let slide: ProSlide, width: Double, waits: Bool
    @State private var image: CGImage?
    @Environment(\.mediaFinder) private var find
    /// `waits`: it is not drawn again at every step of a drag or with every letter.
    public init(_ slide: ProSlide, width: Double, waits: Bool = false) { self.slide = slide; self.width = width; self.waits = waits }
    public var body: some View {
        ZStack { Color.black; if let image { Image(decorative: image, scale: 2).resizable() } }
            .aspectRatio(slide.size.width / max(slide.size.height, 1), contentMode: .fit)
            .task(id: Key(raw: slide.raw, width: width, find: find)) {
                let s = slide, w = width * 2, find = find
                if waits, image != nil { try? await Task.sleep(for: .milliseconds(120)); guard !Task.isCancelled else { return } }
                let r = await Task.detached(priority: .userInitiated) {
                    var d = SlideRenderer(); d.image = { ImageCache.shared.image(find($0.url), from: $0.start) }
                    return d.image(s, pixels: CGSize(width: w, height: w * s.size.height / max(s.size.width, 1)))
                }.value
                if !Task.isCancelled { image = r }
            }
    }
    private struct Key: Equatable { let raw: WireMessage, width: Double, find: MediaFinder }
}
