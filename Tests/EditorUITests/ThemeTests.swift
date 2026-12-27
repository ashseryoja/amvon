import AppKit
import Testing
import Core
import ProFormat
import Render
@testable import EditorUI

@Suite(.serialized) @MainActor struct ThemeFiles {
    @Test func createRenameDuplicateDelete() throws {
        let d = try Desk(), s = ThemeStore(d.context.workspace), w = d.context.workspace
        #expect(s.create("Evening") == "Evening"); #expect(s.create("Evening") == "Evening 2"); #expect(s.names == ["Evening", "Evening 2"])
        let id = w.theme("Evening")!.slides[0].id
        w.looks.items = [LookSpec(name: "Main")]; w.looks.items[0].screens[UUID()] = { var x = LookSpec.Screen(); x.theme = ThemeReference(theme: "Evening", slideID: id); return x }()
        #expect(s.uses("Evening") == ["Look “Main”"]); #expect(s.rename("Evening", to: "Songs/Night") == "Songs/Night"); #expect(w.looks.items[0].screens.values.first?.theme?.theme == "Songs/Night"); #expect(w.themeSlide(ThemeReference(theme: "Songs/Night", slideID: id)) != nil)
        #expect(s.rename("Songs/Night", to: "Songs/NIGHT") == "Songs/NIGHT"); #expect(s.names.contains("Songs/NIGHT") && w.looks.items[0].screens.values.first?.theme?.theme == "Songs/NIGHT"); #expect(s.rename("Songs/NIGHT", to: "Songs/Night") == "Songs/Night")
        let c = s.duplicate("Songs/Night"); #expect(c == "Songs/Night copy"); #expect(w.theme(c!)!.slides[0].id != id); #expect(w.theme(c!)!.slides.map(\.name) == ["Words", "Two languages"])
        #expect(s.free("../../escape") == "../../escape" || !s.free("../../escape").contains(".."))
    }
    @Test func editingSavesUndoesAndKeepsUnknownFields() throws {
        let d = try Desk(), s = ThemeStore(d.context.workspace); var t = ThemeStore.starter(); t.raw.set(90, string: "future theme"); t.slides[0].raw.set(91, string: "future slide"); #expect(s.create("Evening", t) != nil)
        let h = ThemeHost("Evening", s)!, e = SlideEditor(d.context, h); #expect(e.slides.map(\.name) == ["Words", "Two languages"])
        e.selection = [e.elements[0].id]; e.applySelected("Move") { $0.frame.x = 500 }; e.commit(); e.insertShape(.ellipse, name: "Circle"); e.commit(); h.rename(h.slides[0].id, "Verse"); h.save()
        let r = d.context.workspace.theme("Evening")!; #expect(r.raw.string(90) == "future theme" && r.slides[0].raw.string(91) == "future slide"); #expect(r.slides[0].name == "Verse"); #expect(r.slides[0].slide.elements.map(\.frame.x)[0] == 500); #expect(r.slides[0].slide.elements.allSatisfy { ($0.raw.int(4) ?? 0) & 1 == 1 })
        #expect(try FileManager.default.contentsOfDirectory(atPath: d.context.workspace.backupsURL.path).contains { $0.hasPrefix("Theme Evening") })
        h.undo.undo(); #expect(h.slides[0].name == "Words"); h.undo.undo(); h.undo.undo(); #expect(!h.undo.canUndo); #expect(h.theme.encoded() == t.encoded())
        e.addSlide(copying: true); #expect(h.theme.slides.count == 3); #expect(Set(h.theme.slides.map(\.id)).count == 3); e.deleteSlide(); #expect(h.theme.slides.count == 2)
    }
    @Test func applyingWritesTheLookAndKeepsWords() throws {
        let d = try Desk(slides: 3); var t = ThemeStore.starter().slides[1].slide; t.background = ProColor(0.3, 0, 0)
        var l = t.elements; l[0].edit { TextStyle.setSize(140, &$0) }; var line = ProElement.shape("Line", frame: ProRect(0, 1000, 1920, 20)); line.raw.set(4, int: 1); line.buildIn = ProBuild(); l.append(line); t.elements = l; t.buildOrder = [line.buildIn!.id]
        let ids = d.slide().elements.map(\.id), pick = d.doc.content.cues.prefix(2).map(\.id)
        Themes.apply(t, to: d.doc, cues: pick)
        let p = try ProPresentation(data: d.doc.content.encoded()), a = p.cues[0].slide!, b = p.cues[1].slide!
        #expect(RichText.plain(a.element(ids[0])!) == "Morning light\nover the hills"); #expect(a.element(ids[0])!.frame == t.elements[0].frame); #expect(TextStyle.font(RichText.styled(a.element(ids[0])!).attributes(at: 0, effectiveRange: nil)).pointSize == 140)
        #expect(a.element(ids[0])!.raw.string(66) == "future element" && a.raw.string(77) == "future slide"); #expect(a.background.looks(like: ProColor(0.3, 0, 0))); #expect(p.cues[2].slide == d.slide(2)); #expect(p.cues[2].slide!.background != a.background)
        let x = a.elements.first { $0.name == "Line" }!, y = b.elements.first { $0.name == "Line" }!; #expect(x.id != y.id && x.id != line.id && x.buildIn!.id != y.buildIn!.id); #expect(a.buildOrder == [x.buildIn!.id])
        // Another theme replaces what the first one brought, and it is one step to go back.
        Themes.apply(ThemeStore.starter().slides[0].slide, to: d.doc, cues: nil); #expect(!d.slide().elements.contains { $0.name == "Line" }); #expect(RichText.plain(d.slide().element(ids[0])!) == "Morning light\nover the hills"); #expect(d.slide().element(ids[1]) != nil)
        d.doc.undo.undo(); d.doc.undo.undo(); #expect(!d.doc.undo.canUndo)
    }
    @Test func quickStyleReachesTheChosenSlidesAndBoxes() throws {
        let d = try Desk(slides: 3); d.context.documents.selectedCues = Set(d.doc.content.cues.prefix(2).map(\.id)); let m = QuickStyleModel(d.context, d.doc)
        #expect(!m.whole && m.picked.count == 2 && m.names == ["Main", "Translation"])
        func size(_ s: Int, _ e: Int) -> Double { TextStyle.font(RichText.styled(d.slide(s).elements[e]).attributes(at: 0, effectiveRange: nil)).pointSize }
        m.box = "Translation"; m.style("Text size") { TextStyle.setSize(33, &$0) }; #expect([size(0, 0), size(0, 1), size(1, 1), size(2, 1)] == [96, 33, 33, 48]); #expect(d.doc.undo.undoActionName == "Text size")
        m.box = nil; m.whole = true; m.change("Text shadow") { $0.textShadow = ProShadow(); $0.textShadowEnabled = true }; #expect(d.doc.content.cues.allSatisfy { $0.slide!.elements.allSatisfy(\.textShadowEnabled) })
        m.style("Text size") { TextStyle.setSize(400, &$0) }; #expect(m.tight == 3); d.doc.undo.undo(); d.doc.undo.undo(); d.doc.undo.undo(); #expect(!d.doc.undo.canUndo)
        #expect(d.slide().elements[0].raw.string(66) == "future element")
    }
    @Test func moduleRegistersEverything() throws {
        let d = try Desk(), m = EditorUIModule(); m.activate(d.context); let ui = d.context.ui
        #expect(ui.entries(.mode).map(\.id) == ["edit", "reflow"]); #expect(ui.entries(.window).map(\.id) == ["themes"]); #expect(ui.entries(.toolbar).map(\.id) == ["quickStyle"]); #expect(d.context.editSlide != nil)
        // Keys do not clash with each other.
        let keys = EditorCommand.menu.filter { !$0.key.isEmpty }.map { "\($0.mods.rawValue) \($0.key)" }; #expect(Set(keys).count == keys.count)
    }
}
private extension ProElement { mutating func edit(_ f: (inout TextStyle.Attributes) -> Void) { MainActor.assumeIsolated { SlideEditor.restyle(&self, f) } } }
