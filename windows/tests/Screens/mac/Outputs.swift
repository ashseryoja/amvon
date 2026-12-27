import AppKit
import Core
import ProFormat
import Render

// What the Mac app puts on air, as the measure of the Windows one: `run <folder>` writes scenes.json, a workspace and a picture of every scene. LikeTheMacTests draws them again.

let folder = URL(fileURLWithPath: CommandLine.arguments[1]), space = CGColorSpace(name: CGColorSpace.sRGB)!
func words(_ s: String, _ size: Double, _ font: String = "Arial-BoldMT", _ c: ProColor = .white) -> Data { NSAttributedString(string: s, attributes: RichText.attributes(font: font, size: size, color: c)).rtfData! }
func text(_ name: String, _ s: String, _ size: Double, _ f: ProRect) -> ProElement { ProElement(name: name, frame: f, rtf: words(s, size)) }
func box(_ f: ProRect, _ c: ProColor, _ name: String = "") -> ProElement { var e = ProElement(name: name, frame: f); e.fillEnabled = true; e.fillColor = c; return e }
func slide(_ e: [ProElement], _ c: ProColor? = nil) -> ProSlide { var s = ProSlide(size: ProSize(1920, 1080)); s.elements = e; if let c { s.drawsBackground = true; s.background = c }; return s }
func build(_ s: ProBuild.Start, _ k: Transition.Kind, _ d: Double = 1, delay: Double = 0) -> ProBuild { ProBuild(start: s, delay: delay, transition: Transition(k, duration: d)) }

let orange = ProColor(0.9, 0.5, 0.1), navy = ProColor(0.1, 0.2, 0.5), teal = ProColor(0.1, 0.6, 0.5)
let one = slide([box(ProRect(200, 200, 700, 680), orange), text("Main", "First words", 150, ProRect(100, 380, 1720, 320))], navy)
let two = slide([box(ProRect(1000, 150, 760, 500), ProColor(0.9, 0.9, 0.8, 0.5)), text("Main", "Then others", 150, ProRect(100, 500, 1720, 320))], teal)
let clear = slide([box(ProRect(1100, 300, 600, 500), ProColor(0.8, 0.1, 0.3))])

let app = NSApplication.shared; app.setActivationPolicy(.prohibited)
MainActor.assumeIsolated {
    try? FileManager.default.removeItem(at: folder.appendingPathComponent("workspace"))
    let ws = Workspace(root: folder.appendingPathComponent("workspace")), context = AppContext(workspace: ws), live = context.live
    var hall = ScreenSpec(name: "Hall"); hall.background = ProColor(0, 0, 0.3)
    var band = ScreenSpec(name: "Band", isStage: true); band.size = ProSize(1920, 1080)
    ws.timers.items = [TimerSpec(name: "Talk", kind: .countdown(seconds: 300))]
    var logo = PropSpec(name: "Logo", slide: slide([box(ProRect(1500, 60, 340, 200), ProColor(0.2, 0.8, 0.9, 0.7)), text("Name", "Logo", 90, ProRect(1500, 80, 340, 160))]).raw.encoded()); logo.transition = Transition(.dissolve, duration: 1)
    ws.props.items = [logo]
    let round = MaskSpec(name: "Bar", slide: slide([box(ProRect(0, 900, 1920, 180), .black)]).raw.encoded()); ws.masks.items = [round]
    var plain = LookSpec(name: "All"), masked = LookSpec(name: "Masked"), few = LookSpec(name: "Slide only")
    var a = LookSpec.Screen(); a.mask = round.id; masked.screens[hall.id] = a; var b = LookSpec.Screen(); b.layers = [.slide]; few.screens[hall.id] = b; plain.transition = Transition(.dissolve, duration: 1); masked.transition = plain.transition
    ws.looks.items = [plain, masked, few]; ws.screens.items = [hall, band]
    // One box for everything a stage can show, except what changes with the time of day.
    var all = StageLayoutSpec(name: "All kinds"); all.background = ProColor(0.05, 0.05, 0.1)
    let kinds: [StageLayoutSpec.Content] = [.currentSlideText, .nextSlideText, .currentSlideImage, .nextSlideImage, .text("Fixed words"), .timer(ws.timers.items[0].id), .groupName, .slideCount, .screenPreview(hall.id), .videoCountdown, .timecode, .currentSlideText]
    for (i, k) in kinds.enumerated() { var x = StageLayoutSpec.Box(k, frame: ProRect(Double(i % 4) * 480 + 20, Double(i / 4) * 360 + 20, 440, 320)); x.font = "Arial-BoldMT"; x.size = 70; x.alignment = i % 3; x.color = i % 2 == 0 ? .white : ProColor(1, 0.8, 0.3); x.fitsText = i != 11; x.growsText = i == 4; all.boxes.append(x) }
    ws.stageLayouts.items = [all] + StageLayoutSpec.startingLayouts.map { var l = $0; for i in l.boxes.indices { l.boxes[i].font = "Arial-BoldMT" }; return l }
    for s in [ws.timers.save, ws.props.save, ws.masks.save, ws.looks.save, ws.screens.save, ws.stageLayouts.save] { s() }

    var scenes: [[String: Any]] = []
    /// `wait`: seconds after the last change.
    @MainActor func scene(_ name: String, _ screen: ScreenSpec, layout: Int? = nil, first: ProSlide?, second: ProSlide? = nil, _ t: Transition = Transition(.cut, duration: 0), wait: Double = 0, clicks: Int = 0, look: Int = 0, props: Bool = false, announcement: ProSlide? = nil, timer: Double? = nil) {
        func on(_ s: ProSlide) -> LiveSlide { var l = LiveSlide(document: nil, cueID: "c", slide: s, groupName: "Verse", index: 2, total: 9, next: two); l.buildStep = 0; return l }
        live.slide = nil; live.announcement = nil; live.props = []; live.slideTransition = Transition(.cut, duration: 0); live.lookID = ws.looks.items[look].id; live.videoRemaining = timer; live.timecode = timer == nil ? "" : "01:00:12:05"; live.timerText = timer == nil ? [:] : [ws.timers.items[0].id: "4:05"]; live.timerSeconds = timer == nil ? [:] : [ws.timers.items[0].id: 245]
        if let layout { ws.screens.items[1].stageLayout = ws.stageLayouts.items[layout].id }
        live.slide = first.map(on)
        let picture = makePicture(context, screen.id), size = CGSize(width: 480, height: 270)
        picture.resize(to: size, scale: 1); picture.refresh(animated: false)
        let frames = FrameRenderer(picture.root, size: size)!
        _ = frames.image()
        live.slideTransition = t
        if props { live.props = [logo.id] }
        live.announcement = announcement.map(on)
        if let second { live.slide = on(second) }
        if clicks > 0 { live.slide?.buildStep = clicks }
        picture.refresh(animated: true); CATransaction.flush()
        let start = CACurrentMediaTime(); _ = frames.image(at: start)
        let i = frames.image(at: start + wait)!
        let c = CGContext(data: nil, width: 480, height: 270, bitsPerComponent: 8, bytesPerRow: 0, space: space, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!; c.draw(i, in: CGRect(origin: .zero, size: size))
        try! NSBitmapImageRep(cgImage: c.makeImage()!).representation(using: .png, properties: [:])!.write(to: folder.appendingPathComponent(name + ".png"))
        var o: [String: Any] = ["name": name, "screen": screen.id.uuidString, "transition": t.kind.rawValue, "duration": t.duration, "wait": wait, "clicks": clicks, "look": look, "props": props]
        for (k, s) in [("first", first), ("second", second), ("announcement", announcement)] { if let s { o[k] = s.raw.encoded().base64EncodedString() } }
        if let layout { o["layout"] = layout }; if let timer { o["timer"] = timer }
        scenes.append(o)
    }
    scene("slide", hall, first: one)
    scene("nothing", hall, first: nil)
    scene("prop over it", hall, first: one, props: true, announcement: clear)
    scene("prop appears", hall, first: one, wait: 0.35, props: true)
    scene("mask", hall, first: two, look: 1, props: true)
    scene("slide only", hall, first: clear, look: 2, props: true, announcement: one)
    for k in Transition.Kind.allCases where k != .cut { scene("\(k.rawValue) 0.35", hall, first: one, second: two, Transition(k, duration: 1), wait: 0.35); scene("\(k.rawValue) 0.75", hall, first: one, second: clear, Transition(k, duration: 1), wait: 0.75) }
    func object(_ i: Int, _ f: (inout ProElement) -> Void) -> ProElement { var e = box(ProRect(Double(i % 3) * 640 + 60, Double(i / 3) * 540 + 60, 520, 420), [orange, teal, ProColor(0.8, 0.8, 0.9), navy, orange, teal][i], "\(i)"); f(&e); return e }
    let builds = slide([object(0) { $0.buildIn = build(.withSlide, .dissolve) }, object(1) { $0.buildIn = build(.withSlide, .slideLeft, delay: 0.2) }, object(2) { $0.buildIn = build(.onClick, .wipe) }, object(3) { $0.buildOut = build(.onClick, .slideUp) }, object(4) { $0.buildIn = build(.afterPrevious, .zoom, 0.5) }, object(5) { _ in }], ProColor(0.05, 0.05, 0.05))
    scene("builds by themselves", hall, first: nil, second: builds, wait: 0.5)
    scene("builds after a click", hall, first: builds, wait: 0.4, clicks: 1)
    for (n, d) in [("left", ProScroller.Direction.left), ("up", .up)] {
        var e = text("Line", d == .up ? "One line\nand another\nand a third" : "Words that run along the lower edge", 110, d == .up ? ProRect(200, 100, 1500, 500) : ProRect(200, 800, 1500, 200)); e.fillEnabled = true; e.fillColor = navy
        var s = ProScroller(); s.isEnabled = true; s.rate = 0.5; s.direction = d; s.startsOffScreen = true; s.fadeStart = 0.1; s.fadeEnd = 0.1; e.scroller = s
        for w in [2.0, 7.0] { scene("runs \(n) \(Int(w))", hall, first: nil, second: slide([e]), wait: w) }
    }
    scene("stage, all kinds", band, layout: 0, first: one, timer: 75)
    for i in 1...3 { scene("stage layout \(i)", band, layout: i, first: two) }
    try! JSONSerialization.data(withJSONObject: scenes, options: [.sortedKeys, .prettyPrinted, .withoutEscapingSlashes]).write(to: folder.appendingPathComponent("scenes.json"))
    print("\(scenes.count) scenes")
}
