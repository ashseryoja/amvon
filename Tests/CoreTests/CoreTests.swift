import AppKit
import Testing
import ProFormat
@testable import Core
@testable import Render

@MainActor func temporaryContext() -> AppContext { AppContext(workspace: Workspace(root: FileManager.default.temporaryDirectory.appendingPathComponent("amvon-\(UUID())"))) }
func rtf(_ s: String, _ font: String = "Helvetica", _ size: Double = 80, _ color: ProColor = .white) -> Data { NSAttributedString(string: s, attributes: RichText.attributes(font: font, size: size, color: color)).rtfData! }
func box(_ name: String, _ text: Data, _ y: Double = 0) -> ProElement { ProElement(name: name, frame: ProRect(0, y, 1920, 500), rtf: text) }

@Suite struct ThemingRules {
    let theme: ProSlide = {
        var s = ProSlide(size: ProSize(1920, 1080))
        let main = inCapitals(box("Armenian", rtf("Sample", "Georgia", 108)))
        s.elements = [box("Original", rtf("Sample", "Helvetica Neue", 42), 1190), main]
        return s
    }()
    func slide(_ e: [ProElement]) -> ProSlide { var s = ProSlide(size: ProSize(1920, 1080)); s.elements = e; return s }
    func font(_ e: ProElement, _ i: Int = 0) -> NSFont { RichText.parse(e.rtf).attribute(.font, at: i, effectiveRange: nil) as! NSFont }

    @Test func matchesByNameInAnyOrder() {
        for order in [["Original", "Armenian"], ["Armenian", "Original"]] {
            let r = Theming.apply(theme, to: slide(order.map { box($0, rtf($0.lowercased(), "Arial", 200)) }))
            for e in r.elements { #expect(font(e).pointSize == (e.name == "Armenian" ? 108 : 42)); #expect(RichText.parse(e.rtf).string == e.name.lowercased()) }
            #expect(RichText.display(r.elements.first { $0.name == "Armenian" }!).string == "ARMENIAN")
        }
    }
    @Test func unnamedBoxTakesTheVisiblePlace() {
        let r = Theming.apply(theme, to: slide([box("", rtf("a")), box("Foo", rtf("b"))]))
        #expect(font(r.elements[0]).pointSize == 108); #expect(font(r.elements[1]).pointSize == 42)
    }
    @Test func extraBoxKeepsItsLook() {
        let r = Theming.apply(theme, to: slide([box("Armenian", rtf("a")), box("Original", rtf("b")), box("Third", rtf("c", "Arial", 33), 300)]))
        #expect(font(r.elements[2]).pointSize == 33); #expect(r.elements[2].frame.y == 300)
    }
    @Test func onlyLocalColourSurvives() {
        let s = NSMutableAttributedString(attributedString: RichText.parse(rtf("one two three")))
        s.addAttribute(.foregroundColor, value: NSColor.red, range: NSRange(location: 4, length: 3))
        func color(_ d: Data, _ i: Int) -> ProColor { ProColor(RichText.parse(Theming.apply(theme, to: slide([box("Armenian", d)])).elements[0].rtf).attribute(.foregroundColor, at: i, effectiveRange: nil) as! NSColor) }
        #expect(color(s.rtfData!, 5).g < 0.3); #expect(color(s.rtfData!, 0).g > 0.9)
        #expect(color(rtf("all red", "Arial", 80, ProColor(1, 0, 0)), 0).g > 0.9)
    }
    @Test func sourceIsNotChanged() { let s = slide([box("Armenian", rtf("a"))]); let before = s.raw.encoded(); _ = Theming.apply(theme, to: s); #expect(s.raw.encoded() == before) }
}
@Test func scalingFitsLongText() {
    let long = RichText.parse(rtf(String(repeating: "word ", count: 200)))
    let size = ProSize(800, 300)
    #expect(RichText.height(RichText.fitted(long, size: size, mode: .fontDown), width: 800) <= 300)
    #expect(RichText.fitted(long, size: size, mode: .none) === long)
    let short = RichText.fitted(RichText.parse(rtf("Hi", "Helvetica", 10)), size: size, mode: .fontBoth)
    #expect((short.attribute(.font, at: 0, effectiveRange: nil) as! NSFont).pointSize > 100)
}
@Test func rendererDrawsTextUprightAndClipped() throws {
    var s = ProSlide(size: ProSize(1920, 1080)); s.elements = [box("", rtf("LLL", "Helvetica", 200))]
    let img = try #require(SlideRenderer().image(s, pixels: CGSize(width: 480, height: 270)))
    let rep = NSBitmapImageRep(cgImage: img)
    func ink(_ rows: Range<Int>) -> Int { rows.reduce(0) { n, y in n + (0..<480).filter { (rep.colorAt(x: $0, y: y)?.alphaComponent ?? 0) > 0.5 }.count } }
    #expect(ink(0..<125) > 100); #expect(ink(126..<270) == 0)
    let rows = (0..<125).filter { ink($0..<$0 + 1) > 0 }
    #expect(ink(rows.last! - 2..<rows.last!) > ink(rows.first! + 1..<rows.first! + 3)) // the foot of L is at the bottom
}
@MainActor @Suite struct LiveBehaviour {
    @Test func savesWithBackupAndUndo() throws {
        let c = temporaryContext(); let d = try c.documents.create(named: "A/B: song", in: c.workspace.libraries[0])
        let before = try Data(contentsOf: d.url)
        d.edit("Rename") { $0.name = "New" }; try d.save()
        #expect(try ProPresentation(data: Data(contentsOf: d.url)).name == "New")
        #expect(try FileManager.default.contentsOfDirectory(at: c.workspace.backupsURL, includingPropertiesForKeys: nil).count == 1)
        d.undo.undo(); try d.save(); #expect(try Data(contentsOf: d.url) == before)
    }
    @Test func savesAddedSlidesAndGroups() throws {
        let c = temporaryContext(); let d = try c.documents.create(named: "A", in: c.workspace.libraries[0])
        d.edit("Add") { p in
            var n = ProCue.blank(size: ProSize(1920, 1080)); n.slide?.elements = [box("Original", rtf("Hi"))]
            var g = ProGroup(name: "Chorus", color: .white); g.cueIDs = [n.id]; p.cues.append(n); p.groups.append(g)
        }
        try d.save()
        let r = try ProPresentation(data: Data(contentsOf: d.url))
        #expect(r.sequence().map(\.group.name) == ["Verse 1", "Chorus"]); #expect(RichText.plain(r.sequence()[1].cue.slide!.elements[0]) == "Hi")
    }
    @Test func refusesToOverwriteOutsideChanges() throws {
        let c = temporaryContext(); let d = try c.documents.create(named: "A", in: c.workspace.libraries[0])
        var other = d.content; other.name = "Changed elsewhere"; try other.encoded().write(to: d.url)
        d.edit("Rename") { $0.name = "Mine" }
        #expect(throws: DocumentError.self) { try d.save() }
        #expect(try ProPresentation(data: Data(contentsOf: d.url)).name == "Changed elsewhere")
    }
    @Test func stepsClearsAndRunsMacros() throws {
        let c = temporaryContext(); let d = try c.documents.create(named: "A", in: c.workspace.libraries[0]); c.documents.current = d
        d.edit("Add") { p in let n = ProCue.blank(size: ProSize(1920, 1080)); p.cues.append(n); p.groups[0].cueIDs.append(n.id) }
        #expect(c.commands.run(.nextSlide)); #expect(c.live.slide?.index == 0); #expect(c.live.slide?.next != nil)
        #expect(c.commands.run(.nextSlide)); #expect(c.live.slide?.index == 1); #expect(!c.commands.run(.nextSlide))
        var m = MacroSpec(name: "Loop"); m.commands = [.macro(id: m.id, name: ""), sign("hi"), .clear(.slide)]; c.workspace.macros.items = [m]
        c.commands.run(.macro(id: m.id, name: "")); #expect(c.live.props.contains(signID("hi"))); #expect(c.live.slide == nil)
    }
    @Test func outputShowsAndClears() throws {
        let c = temporaryContext(); let v = OutputView(context: c, screenID: c.workspace.screens.items[0].id); v.layoutSubtreeIfNeeded()
        var s = ProSlide(size: ProSize(1920, 1080)); s.elements = [box("", rtf("Hi"))]
        func shown() -> Int { v.layer!.sublayers!.reduce(0) { $0 + ($1.sublayers?.count ?? 0) } }
        c.live.slideTransition = Transition(.cut)
        c.live.slide = LiveSlide(document: nil, cueID: "x", slide: s); v.refresh(); #expect(shown() == 1)
        c.live.clear(.slide); v.refresh(); #expect(shown() == 0)
    }
}
/// Capitals the way ProPresenter stores them: on the object and on the words themselves.
func inCapitals(_ e: ProElement) -> ProElement {
    var e = e; let s = NSMutableAttributedString(attributedString: RichText.styled(e)); s.addAttribute(.proCaps, value: ProElement.Capitalization.allCaps.rawValue, range: NSRange(location: 0, length: s.length))
    let place = e.verticalAlignment; RichText.store(s, in: &e); e.verticalAlignment = place; return e
}

/// A command that leaves a trace and needs nothing set up: it shows the prop called this.
func sign(_ name: String) -> Command { .prop(signID(name), on: true) }
func signID(_ name: String) -> UUID { var b = Array(name.utf8.prefix(16)); b += Array(repeating: 0, count: 16 - b.count); return UUID(uuid: (b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15])) }
