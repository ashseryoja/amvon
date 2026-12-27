import AppKit
import Testing
import ProFormat
@testable import Core
@testable import Render
@testable import Screens

@MainActor func temporaryContext() -> AppContext { AppContext(workspace: Workspace(root: FileManager.default.temporaryDirectory.appendingPathComponent("amvon-screens-\(UUID())"))) }
func words(_ s: String, _ font: String = "Helvetica", _ size: Double = 80, _ color: ProColor = .white) -> Data { NSAttributedString(string: s, attributes: RichText.attributes(font: font, size: size, color: color)).rtfData! }
func textBox(_ name: String, _ text: Data, _ f: ProRect = ProRect(0, 0, 1920, 500)) -> ProElement { ProElement(name: name, frame: f, rtf: text) }
func colorBox(_ f: ProRect, _ c: ProColor, name: String = "") -> ProElement { var e = ProElement(name: name, frame: f); e.fillEnabled = true; e.fillColor = c; return e }
func makeSlide(_ e: [ProElement], background: ProColor? = nil) -> ProSlide {
    var s = ProSlide(size: ProSize(1920, 1080)); s.elements = e
    if let background { s.drawsBackground = true; s.background = background }
    return s
}
let red = ProColor(1, 0, 0), green = ProColor(0, 1, 0), blue = ProColor(0, 0, 1)

/// One output drawn into a small texture, at any moment of its animations.
@MainActor final class Bench {
    static let size = CGSize(width: 192, height: 108)
    let context: AppContext, picture: any ScreenPicture, frames: FrameRenderer
    var live: LiveState { context.live }
    init(_ c: AppContext? = nil, stage: Bool = false) throws {
        context = c ?? temporaryContext()
        let id = context.workspace.screens.items.first { $0.isStage == stage }!.id
        picture = makePicture(context, id)
        picture.resize(to: Self.size, scale: 1)
        frames = try #require(FrameRenderer(picture.root, size: Self.size))
        context.live.slideTransition = Core.Transition(.cut)
    }
    func put(_ s: ProSlide, _ t: Core.Transition = Core.Transition(.cut)) { live.slideTransition = t; live.slide = LiveSlide(document: nil, cueID: "x", slide: s); picture.refresh(animated: true) }
    func pixels(after seconds: Double = 0) throws -> Pixels { Pixels(try #require(frames.image(at: CACurrentMediaTime() + seconds))) }
}
struct Pixels {
    let width: Int, height: Int
    private var bytes: [UInt8]
    init(_ i: CGImage) {
        width = i.width; height = i.height; bytes = [UInt8](repeating: 0, count: i.width * i.height * 4)
        let c = CGContext(data: &bytes, width: width, height: height, bitsPerComponent: 8, bytesPerRow: width * 4, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
        c.setBlendMode(.copy); c.draw(i, in: CGRect(x: 0, y: 0, width: width, height: height))
    }
    /// Position in canvas units of a 1920 by 1080 slide, from the top left.
    func at(_ x: Double, _ y: Double) -> ProColor {
        let i = (min(height - 1, Int(y / 1080 * Double(height))) * width + min(width - 1, Int(x / 1920 * Double(width)))) * 4
        return ProColor(Double(bytes[i]) / 255, Double(bytes[i + 1]) / 255, Double(bytes[i + 2]) / 255, Double(bytes[i + 3]) / 255)
    }
    /// Share of lit pixels inside a rectangle of the slide.
    func ink(_ r: ProRect) -> Double {
        var n = 0, all = 0
        for y in stride(from: r.y + 5, to: r.y + r.height, by: 10) { for x in stride(from: r.x + 5, to: r.x + r.width, by: 10) { all += 1; let c = at(x, y); if max(c.r, c.g, c.b) > 0.4 { n += 1 } } }
        return Double(n) / Double(max(all, 1))
    }
}
func near(_ a: Double, _ b: Double, _ tolerance: Double = 0.08) -> Bool { abs(a - b) <= tolerance }
/// Capitals the way ProPresenter stores them: on the object and on the words themselves.
func inCapitals(_ e: ProElement) -> ProElement {
    var e = e; let s = NSMutableAttributedString(attributedString: RichText.styled(e)); s.addAttribute(.proCaps, value: ProElement.Capitalization.allCaps.rawValue, range: NSRange(location: 0, length: s.length))
    let place = e.verticalAlignment; RichText.store(s, in: &e); e.verticalAlignment = place; return e
}
