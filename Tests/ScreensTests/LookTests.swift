import AppKit
import Testing
import ProFormat
@testable import Core
@testable import Render
@testable import Screens

@Suite(.serialized) @MainActor struct Looks {
    /// Every layer in its own colour and corner, so one picture tells which layers are there.
    private func bench() throws -> (Bench, UUID) {
        let c = temporaryContext(), ws = c.workspace, b = try Bench(c), id = ws.screens.items[0].id
        ws.props.items = [PropSpec(name: "P", slide: makeSlide([colorBox(ProRect(960, 0, 960, 540), green)]).raw.encoded())]
        c.live.props = [ws.props.items[0].id]
        c.live.shownTimer = LiveTimer(id: UUID(), slide: makeSlide([colorBox(ProRect(0, 960, 1920, 120), blue)]), transition: .init(.cut))
        c.live.announcement = LiveSlide(document: nil, cueID: "a", slide: makeSlide([colorBox(ProRect(960, 540, 960, 300), blue)]))
        b.put(makeSlide([colorBox(ProRect(0, 0, 960, 540), red)]))
        return (b, id)
    }
    @Test func eachLayerObeysItsSwitch() throws {
        let (b, id) = try bench(), c = b.context, controller = LookController(c, preferences: Store(c.workspace.root.appendingPathComponent("p.json"), defaults: [ScreensPreferences()]))
        controller.editLive { $0.transition = .init(.cut) }
        func seen() throws -> Set<OutputLayer> {
            b.picture.refresh(animated: true); let p = try b.pixels(after: 0.6); var s: Set<OutputLayer> = []
            if p.at(480, 270).r > 0.8 { s.insert(.slide) }; if p.at(1440, 270).g > 0.8 { s.insert(.props) }; if p.at(1440, 700).b > 0.8 { s.insert(.announcements) }; if p.at(30, 1000).b > 0.8 { s.insert(.timers) }
            return s
        }
        #expect(try seen() == [.slide, .props, .announcements, .timers])
        for l in [OutputLayer.slide, .props, .announcements, .timers] {
            controller.editLive { var s = $0.screen(id); s.layers.remove(l); $0.screens[id] = s }
            #expect(try seen() == Set([OutputLayer.slide, .props, .announcements, .timers]).subtracting([l]))
            controller.editLive { var s = $0.screen(id); s.layers.insert(l); $0.screens[id] = s }
        }
        #expect(!controller.isEdited || controller.current.transition.kind == .cut)
    }
    /// From below: background, words, picture of the announcements, their words.
    @Test func announcementsBringTheirOwnPicture() throws {
        final class Colours: MediaSurfaceProvider {
            func makeLayer(for m: LiveMedia) -> CALayer? { let l = CALayer(); l.backgroundColor = CGColor(srgbRed: m.item.name == "back" ? 1 : 0, green: m.item.name == "back" ? 0 : 1, blue: 0, alpha: 1); return l }
            func makeLayer(forInput id: UUID) -> CALayer? { nil }
        }
        let c = temporaryContext(), b = try Bench(c), id = c.workspace.screens.items[0].id, surfaces = Colours(); c.mediaSurfaces = surfaces; c.live.mediaTransition = .init(.cut)
        let l = LookController(c, preferences: Store(c.workspace.root.appendingPathComponent("p.json"), defaults: [ScreensPreferences()])); l.editLive { $0.transition = .init(.cut) }
        c.live.media = LiveMedia(MediaItem(name: "back", path: "/a.png", kind: .image)); b.put(makeSlide([colorBox(ProRect(0, 0, 960, 1080), blue)]))
        func at(_ x: Double) throws -> ProColor { b.picture.refresh(animated: true); return try b.pixels(after: 0.6).at(x, 540) }
        #expect(try at(400).b > 0.8); #expect(try at(1500).r > 0.8)
        c.live.announcementMedia = LiveMedia(MediaItem(name: "own", path: "/b.png", kind: .image)); #expect(try at(400).g > 0.8); #expect(try at(1500).g > 0.8)
        c.live.announcement = LiveSlide(document: nil, cueID: "a", slide: makeSlide([colorBox(ProRect(960, 0, 960, 1080), blue)])); #expect(try at(400).g > 0.8); #expect(try at(1500).b > 0.8)
        l.editLive { var s = $0.screen(id); s.layers.remove(.announcements); $0.screens[id] = s }; #expect(try at(400).b > 0.8); #expect(try at(1500).r > 0.8)
        l.editLive { var s = $0.screen(id); s.layers.insert(.announcements); $0.screens[id] = s }; c.commands.run(.clear(.announcements)); #expect(try at(400).b > 0.8); #expect(try at(1500).r > 0.8)
    }
    @Test func liveChangesDoNotTouchTheSavedLook() {
        let c = temporaryContext(), l = LookController(c, preferences: Store(c.workspace.root.appendingPathComponent("p.json"), defaults: [ScreensPreferences()])), id = c.workspace.screens.items[0].id, saved = c.workspace.looks.items[0]
        l.editLive { $0.screens[id] = { var s = LookSpec.Screen(); s.layers = [.media]; return s }() }
        #expect(l.isEdited && c.look.screen(id).layers == [.media] && c.workspace.looks.items == [saved])
        l.revert(); #expect(!l.isEdited && c.look == saved)
        l.editLive { $0.screens[id] = { var s = LookSpec.Screen(); s.layers = [.media]; return s }() }
        let new = l.saveLive(as: "Media only")
        #expect(l.presets.count == 2 && c.live.lookID == new && !l.isEdited && l.presets[0] == saved)
        l.editLive { $0.transition = .init(.cut) }; l.saveLive(); #expect(l.presets[1].transition.kind == .cut && !l.isEdited)
    }
    @Test func editingTheSavedLookLeavesTheScreensAlone() {
        let c = temporaryContext(), l = LookController(c, preferences: Store(c.workspace.root.appendingPathComponent("p.json"), defaults: [ScreensPreferences()])), id = c.workspace.screens.items[0].id, before = c.look
        l.edit(before.id) { $0.screens[id] = { var s = LookSpec.Screen(); s.layers = []; return s }() }
        #expect(c.look == before && l.isEdited, "still as it was, now different from the saved one")
        c.commands.run(.look(before.id)); #expect(c.look.screen(id).layers.isEmpty && !l.isEdited)
    }
    @Test func createDuplicateRenameDelete() {
        let c = temporaryContext(), l = LookController(c, preferences: Store(c.workspace.root.appendingPathComponent("p.json"), defaults: [ScreensPreferences()])), first = l.presets[0].id
        let a = l.create(), b = l.duplicate(a)!
        #expect(l.presets.map(\.name) == ["Default", "New Look", "New Look copy"]); l.rename(b, "  Talk "); l.rename(b, " "); #expect(l.presets[2].name == "Talk")
        l.use(b); let shown = c.look; l.delete(b); #expect(c.look == shown && l.preset == nil, "deleting what is on air changes nothing there")
        l.delete(a); l.delete(first); #expect(l.presets.map(\.id) == [first], "the last one stays")
        #expect(!c.commands.run(.look(UUID())) || c.live.lookID != nil)
    }
    @Test func theLastLookComesBack() async throws {
        let c = temporaryContext(), store = Store(c.workspace.root.appendingPathComponent("p.json"), defaults: [ScreensPreferences()]), l = LookController(c, preferences: store)
        let id = l.create(); l.use(id); l.editLive { $0.transition = .init(.wipe, duration: 3) }
        try await Task.sleep(for: .milliseconds(50)); store.save(); c.workspace.looks.save()
        let again = AppContext(workspace: Workspace(root: c.workspace.root)), l2 = LookController(again, preferences: Store(c.workspace.root.appendingPathComponent("p.json")))
        #expect(again.live.lookID == id && l2.isEdited && again.look.transition == .init(.wipe, duration: 3))
    }
    @Test func anotherLookCanBeJudgedFirst() throws {
        let (b, id) = try bench(); let v = OutputView(context: b.context, screenID: id); var l = b.context.look; l.screens[id] = { var s = LookSpec.Screen(); s.layers = []; return s }()
        v.look = l; #expect(b.context.look.screen(id).layers.contains(.slide))
        v.look = nil
    }
}

/// The rules of SPEC.md 10b, one by one.
@Suite @MainActor struct CommonStyle {
    let theme: ProSlide = {
        let left = NSAttributedString(string: "x", attributes: RichText.attributes(font: "Georgia", size: 108, color: ProColor(1, 0.9, 0.7), alignment: .left)).rtfData!
        let a = inCapitals(textBox("Main", left, ProRect(92, 60, 1735, 448)))
        return makeSlide([textBox("Second", words("y", "Helvetica Neue", 42), ProRect(92, 1190, 1735, 100)), a])
    }()
    private func style(_ e: ProElement) -> (font: String, size: Double, color: ProColor) { let a = RichText.display(e).attributes(at: 0, effectiveRange: nil), f = a[.font] as! NSFont; return (f.familyName ?? "", f.pointSize, ProColor(a[.foregroundColor] as! NSColor)) }

    @Test func namesMatchInAnyOrder() {
        for order in [["Second", "Main"], ["Main", "Second"], ["main", "SECOND"]] {
            let r = Theming.apply(theme, to: makeSlide(order.map { textBox($0, words($0)) }))
            for e in r.elements { #expect(e.frame == (e.name.lowercased() == "main" ? theme.elements[1] : theme.elements[0]).frame) }
        }
    }
    @Test func unnamedAndUnknownTakeTheMainPlace() {
        #expect(Theming.apply(theme, to: makeSlide([textBox("", words("a"))])).elements[0].frame == theme.elements[1].frame)
        let two = Theming.apply(theme, to: makeSlide([textBox("A", words("a")), textBox("B", words("b"))])).elements
        #expect(two[0].frame == theme.elements[1].frame && two[1].frame == theme.elements[0].frame)
    }
    @Test func aBoxWithoutAPlaceKeepsItsLook() {
        let own = ProRect(10, 20, 300, 100), r = Theming.apply(theme, to: makeSlide([textBox("Main", words("a")), textBox("Second", words("b")), textBox("Extra", words("c", "Courier", 33, green), own)])).elements[2]
        #expect(r.frame == own); let s = style(r); #expect(s.font == "Courier" && s.size == 33 && near(s.color.g, 1) && near(s.color.r, 0))
    }
    @Test func fontSizeCapsAlignmentAndPlaceComeFromTheTheme() {
        let r = Theming.apply(theme, to: makeSlide([textBox("Main", words("quiet water", "Courier", 20, green), ProRect(0, 0, 100, 100))])).elements[0], s = style(r)
        #expect(s.font == "Georgia" && s.size == 108 && near(s.color.r, 1) && near(s.color.g, 0.9) && near(s.color.b, 0.7))
        #expect(RichText.display(r).string == "QUIET WATER"); #expect(RichText.plain(r) == "quiet water", "the words themselves stay as typed")
        #expect((RichText.display(r).attribute(.paragraphStyle, at: 0, effectiveRange: nil) as? NSParagraphStyle)?.alignment == .left)
        #expect(r.frame == theme.elements[1].frame)
    }
    @Test func aWordThatStandsOutStaysThatWay() {
        let t = NSMutableAttributedString(string: "one two three four", attributes: RichText.attributes(font: "Helvetica", size: 50, color: .white)), word = NSRange(location: 4, length: 3)
        t.addAttributes([.foregroundColor: NSColor.red, .font: NSFont(name: "Helvetica-Bold", size: 50)!, .underlineStyle: 1], range: word)
        let r = RichText.display(Theming.apply(theme, to: makeSlide([textBox("Main", t.rtfData!)])).elements[0])
        let inside = r.attributes(at: 5, effectiveRange: nil), outside = r.attributes(at: 0, effectiveRange: nil)
        #expect(ProColor(inside[.foregroundColor] as! NSColor).r > 0.9 && ProColor(inside[.foregroundColor] as! NSColor).g < 0.3)
        #expect(NSFontManager.shared.traits(of: inside[.font] as! NSFont).contains(.boldFontMask) && (inside[.underlineStyle] as? Int ?? 0) != 0)
        #expect((inside[.font] as! NSFont).familyName == "Georgia")
        #expect(near(ProColor(outside[.foregroundColor] as! NSColor).b, 0.7) && !NSFontManager.shared.traits(of: outside[.font] as! NSFont).contains(.boldFontMask) && (outside[.underlineStyle] as? Int ?? 0) == 0)
    }
    @Test func aWhollyColouredTextTakesTheThemeColour() { #expect(near(style(Theming.apply(theme, to: makeSlide([textBox("Main", words("all green", "Helvetica", 50, green))])).elements[0]).color.b, 0.7)) }
    @Test func longTextIsCutUnlessTheThemeShrinksIt() throws {
        let long = makeSlide([textBox("Main", words(String(repeating: "many words here ", count: 12)))]), cut = Theming.apply(theme, to: long).elements[0], cutLayout = TextLayout(cut)
        #expect(cutLayout.scale == 1 && cutLayout.height > cutLayout.area.height && RichText.overflows(cut))
        // Nothing is painted outside the box, above or below it.
        let b = try Bench(); b.put(makeSlide([cut])); let p = try b.pixels()
        #expect(p.ink(ProRect(92, 60, 1735, 448)) > 0.05); #expect(p.ink(ProRect(0, 530, 1920, 500)) == 0); #expect(p.ink(ProRect(0, 0, 1920, 40)) == 0)
        var t = theme; t.elements = t.elements.map { var e = $0; e.textScaling = .fontDown; return e }
        let fits = Theming.apply(t, to: long).elements[0], l = TextLayout(fits)
        #expect(l.scale < 1 && l.height <= l.area.height + 1 && !RichText.overflows(fits))
    }
    @Test func lettersMissingFromTheFontStillShow() throws {
        var t = theme; t.elements = t.elements.map { var e = $0; if e.name == "Main" { e.rtf = words("x", "Apple Chancery", 108) }; return e }
        let b = try Bench(); b.put(Theming.apply(t, to: makeSlide([textBox("Main", words("Առավոտ"))]))); #expect(try b.pixels().ink(ProRect(92, 60, 1735, 448)) > 0.01)
    }
    @Test func theSongItselfNeverChanges() throws {
        let c = temporaryContext(), url = try Sample.song(in: c.workspace), before = try Data(contentsOf: url), ref = try Sample.theme(in: c.workspace), doc = try c.documents.document(url), b = try Bench(c), id = c.workspace.screens.items[0].id
        var l = c.look; l.screens[id] = { var s = LookSpec.Screen(); s.theme = ref; return s }(); c.live.editedLook = l; c.live.lookID = l.id
        c.commands.show(cue: doc.sequence()[0].cue.id, in: doc); b.picture.refresh(animated: false)
        let p = try b.pixels(); #expect(p.ink(ProRect(92, 60, 1735, 448)) > 0.03 && p.ink(ProRect(0, 560, 1920, 500)) == 0, "the second language is below the screen")
        try doc.save(); #expect(try Data(contentsOf: url) == before)
    }
    @Test func aTranslationHiddenByTheThemeIsReported() throws {
        let c = temporaryContext(), url = try Sample.song(in: c.workspace), ref = try Sample.theme(in: c.workspace), t = try #require(c.workspace.themeSlide(ref)), song = try c.documents.document(url).sequence()
        #expect(ThemeFit.outside(t) == [.init(name: "Second", hidden: 1)])
        let over = ThemeFit.overflows(t, song); #expect(over.map(\.position) == [4] && over[0].box == "Main" && over[0].group == "Chorus" && over[0].excess > 1.2)
    }
    @Test func shrinkingChangesOnlyThatAndKeepsACopy() throws {
        let c = temporaryContext(), ws = c.workspace, ref = try Sample.theme(in: ws), file = ws.themesURL.appendingPathComponent(ref.theme + "/Theme"), old = try Data(contentsOf: file), song = try c.documents.document(Sample.song(in: ws)).sequence()
        try ThemeFit.turnOnShrinking(ref, in: ws)
        let t = try #require(ws.themeSlide(ref)); #expect(t.elements.allSatisfy { $0.textScaling == .fontDown } && ThemeFit.overflows(t, song).isEmpty)
        var back = try ProTheme(data: Data(contentsOf: file)); back.slides[0].slide.elements = back.slides[0].slide.elements.map { var e = $0; e.textScaling = .none; return e }
        #expect(back.encoded() == old, "everything else is byte for byte the same")
        let copies = try FileManager.default.contentsOfDirectory(at: ws.backupsURL, includingPropertiesForKeys: nil).filter { $0.lastPathComponent.hasPrefix("Theme ") }
        #expect(copies.count == 1); #expect(try Data(contentsOf: copies[0]) == old)
        #expect(throws: ThemeFit.SaveError.self) { try ThemeFit.turnOnShrinking(ThemeReference(theme: ref.theme, slideID: "none"), in: ws) }
    }
}
