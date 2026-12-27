import AppKit
import Testing
import ProFormat
@testable import Core
@testable import Render

private let sample = ProcessInfo.processInfo.environment["AMVON_SAMPLE"]

/// Writes a presentation with one of everything to `AMVON_SAMPLE`, to be opened in ProPresenter by hand. Skipped otherwise.
@MainActor @Test(.enabled(if: sample != nil)) func compatibilitySample() throws {
    // Words go in the way the editor stores them.
    func words(_ name: String, _ frame: ProRect, _ s: String, _ font: String, _ size: Double, _ c: ProColor = .white, _ a: ProElement.Alignment = .center, caps: Bool = false) -> ProElement {
        var e = ProElement(name: name, frame: frame, rtf: Data()); e.verticalAlignment = .top
        var look = RichText.attributes(font: font, size: size, color: c, alignment: a); if caps { look[.proCaps] = ProElement.Capitalization.allCaps.rawValue }
        RichText.store(NSAttributedString(string: s, attributes: look), in: &e); return e
    }
    func cue(_ name: String, _ bg: ProColor, _ e: [ProElement]) -> ProCue {
        var c = ProCue.blank(size: ProSize(1920, 1080)); var s = c.slide!; s.drawsBackground = true; s.background = bg; s.elements = e; c.slide = s; c.name = name; return c
    }
    let dark = ProColor(0.07, 0.09, 0.14), gold = ProColor(0.95, 0.78, 0.35)
    var title = words("Title", ProRect(160, 220, 1600, 400), "Amvon test\nSecond line", "Helvetica-Bold", 150); title.shadow = ProShadow(); title.shadowEnabled = true
    var note = words("Languages", ProRect(160, 680, 1600, 200), "Привет · Բարեւ · Ünïcode", "Helvetica", 70, gold); note.verticalAlignment = .middle
    var bar = ProElement(name: "Gradient bar", frame: ProRect(200, 200, 700, 260)); bar.setShape(.rounded(0.25)); bar.fillGradient = ProGradient(); bar.fillEnabled = true; bar.strokeEnabled = true; bar.strokeWidth = 8; bar.strokeColor = gold
    var disc = ProElement(name: "Disc", frame: ProRect(1080, 160, 420, 420)); disc.setShape(.ellipse); disc.fill(with: ProColor(0.75, 0.2, 0.25)); disc.fillEnabled = true; disc.rotation = 15; disc.opacity = 0.8
    var built = words("Built", ProRect(200, 640, 1500, 240), "Appears on click", "Helvetica", 90, .white, .left, caps: true); built.buildIn = ProBuild()
    var one = cue("One", dark, [title, note]), two = cue("Two", .black, [bar, disc, built]), three = cue("Three", dark, [words("Title", ProRect(160, 340, 1600, 400), "Last slide", "Helvetica-Bold", 160)])
    one.label = ProLabel("Start", color: gold); one.hotKey = 26; two.advance = ProAdvance(.next, after: 7); three.isEnabled = false
    var order = two.slide!; order.buildOrder = [built.buildIn!.id]; two.slide = order
    // Styles that belong to a part of the text only.
    let mixed = NSMutableAttributedString(string: "Plain, capitals, gold, underlined", attributes: RichText.attributes(font: "Helvetica", size: 80, color: .white))
    func part(_ s: String, _ k: NSAttributedString.Key, _ v: Any) { mixed.addAttribute(k, value: v, range: (mixed.string as NSString).range(of: s)) }
    part("capitals", .proCaps, ProElement.Capitalization.allCaps.rawValue); part("gold", .foregroundColor, gold.ns); part("underlined", .underlineStyle, NSUnderlineStyle.single.rawValue)
    var ranges = words("Parts", ProRect(160, 80, 1600, 200), "", "Helvetica", 80); RichText.store(mixed, in: &ranges)
    var sunset = words("Gradient text", ProRect(160, 760, 1600, 240), "Gradient text", "Helvetica-Bold", 170)
    var fill = RichText.attributes(font: "Helvetica-Bold", size: 170, color: .white); fill[.proFill] = ProTextFill.gradient(ProGradient(stops: [.init(gold, 0), .init(ProColor(0.85, 0.2, 0.3), 1)]), acrossSlide: false)
    RichText.store(NSAttributedString(string: "Gradient text", attributes: fill), in: &sunset)
    var four = cue("Four", dark, [ranges, sunset])
    // A picture of this Mac, on the slide and behind it. Only when asked, so that no path of this Mac gets into the repo.
    if let picture = ProcessInfo.processInfo.environment["AMVON_SAMPLE_PICTURE"] {
        var photo = ProElement(name: "Picture", frame: ProRect(720, 330, 480, 270)); photo.fillEnabled = true; photo.fillMedia = ProMedia(url: URL(fileURLWithPath: picture), content: .image, size: ProSize(1920, 1080))
        var s = four.slide!; s.elements.append(photo); s.drawsBackground = false; four.slide = s
        four.actions.append(ProAction(media: MediaItem(name: "Background", path: picture, kind: .image)))
    }
    var s = one.slide!; s.notesRTF = words("", ProRect(0, 0, 1, 1), "A note for the speaker", "Helvetica", 40).rtf; one.slide = s
    var p = ProPresentation(name: "Amvon compatibility test")
    var a = ProGroup(name: "Verse 1", color: ProColor(0.13, 0.55, 0.6)), b = ProGroup(name: "Chorus", color: ProColor(0.75, 0.2, 0.45)); a.cueIDs = [one.id, two.id]; b.cueIDs = [three.id, four.id]
    p.cues = [one, two, three, four]; p.groups = [a, b]; p.arrangements = [ProArrangement(name: "Short", groupIDs: [b.id, a.id, b.id])]
    try p.encoded().write(to: URL(fileURLWithPath: sample!))
    let back = try ProPresentation(data: Data(contentsOf: URL(fileURLWithPath: sample!))); #expect(back == p)
}

/// ProPresenter hints at text inside anything marked as text, and draws capitals only where the words themselves ask for them.
@Test func objectsAreMarkedTheWayProPresenterReadsThem() {
    let box = ProRect(0, 0, 100, 100)
    #expect(ProElement(name: "Shape", frame: box).raw.int(4) == nil); #expect(ProElement(name: "Words", frame: box, rtf: Data()).raw.int(4) == 3)
    var e = ProElement(name: "Words", frame: box, rtf: Data()); RichText.store(NSAttributedString(string: "Words", attributes: RichText.attributes(font: "Helvetica", size: 20, color: .white)), in: &e)
    e.capitalization = .allCaps; #expect(RichText.display(e).string == "Words")
    var look = RichText.attributes(font: "Helvetica", size: 20, color: .white); look[.proCaps] = 1; RichText.store(NSAttributedString(string: "Words", attributes: look), in: &e)
    #expect(RichText.display(e).string == "WORDS")
}

@MainActor @Test func messagesWithoutThemeDoNotCoverEachOther() {
    let c = temporaryContext(); defer { try? FileManager.default.removeItem(at: c.workspace.root) }
    c.workspace.messages.items = [MessageSpec(name: "A", template: "First"), MessageSpec(name: "B", template: "Second")]
    c.live.messages = c.workspace.messages.items.map { LiveMessage(id: $0.id) }
    let live = LiveValues(c)
    func top(_ i: Int) -> ProRect { live.slide(for: LiveMessage(id: c.workspace.messages.items[i].id))!.elements[0].frame }
    #expect(top(1).y + top(1).height <= top(0).y); let low = top(0)
    c.live.messages.removeFirst(); #expect(top(1) == low)
}
