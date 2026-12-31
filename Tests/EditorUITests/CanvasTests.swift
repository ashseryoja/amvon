import AppKit
import SwiftUI
import Testing
import Core
import ProFormat
import Render
@testable import EditorUI

@Suite(.serialized) @MainActor struct CanvasGestures {
    @Test func movingIsOneUndoStep() throws {
        let d = try Desk(), e = d.editor(), c = canvas(e), id = d.slide().elements[0].id, before = d.doc.content
        c.pull(from: CGPoint(x: 900, y: 400), to: CGPoint(x: 1000, y: 450))
        let f = d.slide().element(id)!.frame
        #expect(f.x == 260 && f.y == 390 && f.width == 1600); #expect(e.selection == [id])
        #expect(d.doc.undo.undoActionName == "Move")
        d.doc.undo.undo(); #expect(d.doc.content == before); #expect(!d.doc.undo.canUndo)
        e.reload(); #expect(e.slide.element(id)!.frame.x == 160)
    }
    @Test func snapsToTheMiddle() throws {
        let d = try Desk(), e = d.editor(), c = canvas(e)
        d.doc.edit("x") { p in var s = p.cues[0].slide!; s.elements = [solidShape(ProRect(100, 100, 300, 200))]; p.cues[0].slide = s }; e.reload()
        // Middle of the slide is 960; stop a little short of it.
        c.pull(from: CGPoint(x: 250, y: 200), to: CGPoint(x: 957, y: 300), [])
        #expect(d.slide().elements[0].frame.x + 150 == 960)
        c.pull(from: CGPoint(x: 960, y: 300), to: CGPoint(x: 950, y: 300), [.command]); #expect(d.slide().elements[0].frame.x + 150 == 950)
    }
    @Test func showsEveryLineABoxIsOn() throws {
        let d = try Desk(), e = d.editor(), c = canvas(e)
        func put(_ l: [ProElement]) { d.doc.edit("x") { p in var s = p.cues[0].slide!; s.elements = l; p.cues[0].slide = s }; e.reload() }
        // As wide as the slide: both edges and the centre at once, and its lower edge in the middle of the slide.
        put([solidShape(ProRect(0, 200, 1920, 200))])
        c.down(c.toView(CGPoint(x: 500, y: 300))); c.moved(c.toView(CGPoint(x: 520, y: 400))); c.moved(c.toView(CGPoint(x: 503, y: 438)))
        #expect(c.snapX == [0, 960, 1920]); #expect(c.snapY == [540]); #expect(abs(e.slide.elements[0].frame.y - 340) < 0.001)
        c.up(c.toView(CGPoint(x: 503, y: 438))); #expect(c.snapX.isEmpty && c.snapY.isEmpty)
        // Another box counts too; resizing shows the lines as well.
        put([solidShape(ProRect(100, 100, 300, 200)), solidShape(ProRect(700, 600, 300, 200))]); e.selection = []
        c.down(c.toView(CGPoint(x: 850, y: 700))); c.moved(c.toView(CGPoint(x: 700, y: 700))); c.moved(c.toView(CGPoint(x: 252, y: 700))); #expect(c.snapX == [100, 250, 400]); c.up(c.toView(CGPoint(x: 252, y: 700)))
        c.down(c.toView(CGPoint(x: 400, y: 800))); c.moved(c.toView(CGPoint(x: 700, y: 900))); c.moved(c.toView(CGPoint(x: 957, y: 930))); #expect(c.snapX == [960] && c.snapY.isEmpty); c.up(c.toView(CGPoint(x: 957, y: 930)))
    }
    @Test func resizesWithTheOppositeCornerFixed() throws {
        let d = try Desk(), e = d.editor(), c = canvas(e)
        d.doc.edit("x") { p in var s = p.cues[0].slide!; s.elements = [solidShape(ProRect(400, 300, 400, 200))]; p.cues[0].slide = s }; e.reload(); let id = e.elements[0].id; e.selection = [id]
        c.pull(from: CGPoint(x: 800, y: 500), to: CGPoint(x: 1000, y: 560)); var f = e.elements[0].frame
        #expect(f.x == 400 && f.y == 300 && abs(f.width - 600) < 1.5 && abs(f.height - 260) < 1.5)
        // Shift keeps the proportions, a turned object keeps its far corner in place.
        e.applySelected("t") { $0.rotation = 90; $0.frame = ProRect(400, 300, 400, 200) }; e.commit()
        let corner = Handle(dx: -1, dy: -1).point(in: e.elements[0].rect).applying(e.elements[0].placed), pulled = Handle(dx: 1, dy: 1).point(in: e.elements[0].rect).applying(e.elements[0].placed)
        c.pull(from: pulled, to: pulled + CGPoint(x: -100, y: 200), [.command, .shift]); f = e.elements[0].frame
        #expect(abs(f.width / f.height - 2) < 0.01 && f.width > 500)
        #expect(Handle(dx: -1, dy: -1).point(in: e.elements[0].rect).applying(e.elements[0].placed).distance(corner) < 0.01)
    }
    @Test func rotatesByTheKnob() throws {
        let d = try Desk(), e = d.editor(), c = canvas(e); e.selection = [e.elements[0].id]
        let k = c.toSlide(c.rotationKnob!), m = CGPoint(x: e.elements[0].rect.midX, y: e.elements[0].rect.midY)
        c.pull(from: k, to: m + CGPoint(x: 300, y: 0), []); #expect(d.slide().elements[0].rotation == 90)
        c.pull(from: c.toSlide(c.rotationKnob!), to: m + CGPoint(x: 0, y: -300), []); #expect(d.slide().elements[0].rotation == 0); #expect(d.slide().elements[0].raw.message(1)?.has(4) == false)
    }
    @Test func marqueeShiftAndBehind() throws {
        let d = try Desk(), e = d.editor(), c = canvas(e); let ids = e.elements.map(\.id)
        c.pull(from: CGPoint(x: 100, y: 300), to: CGPoint(x: 1900, y: 1000), []); #expect(e.selection == Set(ids))
        c.down(c.toView(CGPoint(x: 900, y: 750)), [.shift]); c.up(.zero); #expect(e.selection == [ids[0]])
        c.down(c.toView(CGPoint(x: 20, y: 20))); c.up(c.toView(CGPoint(x: 20, y: 20))); #expect(e.selection.isEmpty)
        e.insert([solidShape(ProRect(160, 340, 1600, 300))], "add"); e.selection = []
        c.down(c.toView(CGPoint(x: 900, y: 400))); c.up(.zero); #expect(e.selection == [e.elements[2].id])
        c.down(c.toView(CGPoint(x: 900, y: 400)), [.command]); c.up(.zero); #expect(e.selection == [ids[0]])
    }
    /// A click chooses what is seen on top, a drag takes what is selected, also from behind.
    @Test func clicksReachTheFrontAndDragsKeepTheSelection() throws {
        let d = try Desk(), e = d.editor(), c = canvas(e), back = e.elements[0].id; e.insert([solidShape(ProRect(160, 340, 1600, 300))], "add"); e.commit(); let front = e.elements[2].id, at = CGPoint(x: 900, y: 400)
        func click(_ m: NSEvent.ModifierFlags = [], _ n: Int = 1) { c.down(c.toView(at), clicks: n, m); c.up(c.toView(at), m) }
        e.selection = [back]; c.pull(from: at, to: CGPoint(x: 1000, y: 400)); #expect(e.selection == [back]); #expect(d.slide().elements[0].frame.x == 260); #expect(d.slide().elements[2].frame.x == 160)
        click(); #expect(e.selection == [front]); click([.command]); #expect(e.selection == [back]); click([.command], 2); #expect(e.typing?.id == back); e.endTyping()
        e.selection = [back]; click(); click([], 2); #expect(e.typing?.id == front)
    }
    /// Words are typed where the click was, not always at their end.
    @Test func doubleClickPutsTheCaretUnderThePointer() throws {
        let d = try Desk(), e = d.editor(), c = canvas(e), l = TextLayout(e.elements[0]).lines()[0]
        func caret(_ x: Double) -> Int { e.endTyping(); c.down(c.toView(CGPoint(x: x, y: l.midY)), clicks: 2); c.up(.zero); return e.typing?.view.selectedRange().location ?? -1 }
        #expect(caret(l.minX + 2) == 0); let m = caret(l.midX); #expect(m > 3 && m < 10); #expect(caret(l.maxX - 2) >= 12)
    }
    @Test func aSlideThatIsGoneMakesRoomForItsNeighbour() throws {
        let d = try Desk(slides: 3), ids = d.doc.content.cues.map(\.id), e = d.editor(1)
        func remove(_ id: String) { d.doc.edit("Delete") { p in p.cues.removeAll { $0.id == id }; for i in p.groups.indices { p.groups[i].cueIDs.removeAll { $0 == id } } }; e.reload() }
        remove(ids[1]); #expect(e.slideID == ids[2]); remove(ids[2]); #expect(e.slideID == ids[0]); #expect(RichText.plain(e.elements[0]).hasPrefix("Morning"))
    }
    @Test func lockedAndHiddenObjectsStay() throws {
        let d = try Desk(), e = d.editor(), c = canvas(e); e.selection = [e.elements[0].id]
        e.applySelected("Lock", includingLocked: true) { $0.isLocked = true }; e.commit(); let f = d.slide().elements[0].frame
        c.pull(from: CGPoint(x: 900, y: 400), to: CGPoint(x: 1100, y: 500)); #expect(d.slide().elements[0].frame == f)
        #expect(c.handles().isEmpty); e.selection = [d.slide().elements[0].id]; e.delete(); #expect(d.slide().elements.count == 2)
    }
    @Test func keysNudgeDeleteAndWalk() throws {
        let d = try Desk(), e = d.editor(), c = canvas(e); _ = c.press(48); #expect(e.selection == [e.elements[0].id])
        _ = c.press(124); _ = c.press(125, [.shift]); let f = d.slide().elements[0].frame; #expect(f.x == 161 && f.y == 350)
        _ = c.press(51); #expect(d.slide().elements.count == 1); d.doc.undo.undo(); #expect(d.slide().elements.count == 2)
        _ = c.press(53); _ = c.press(121); #expect(e.slideID == d.doc.content.cues[1].id)
    }
    @Test func optionDragLeavesACopy() throws {
        let d = try Desk(), e = d.editor(), c = canvas(e); c.pull(from: CGPoint(x: 900, y: 400), to: CGPoint(x: 900, y: 600), [.command, .option])
        let l = d.slide().elements; #expect(l.count == 3); #expect(l[0].frame.y == 340 && l[2].frame.y == 540); #expect(Set(l.map(\.id)).count == 3); #expect(l[2].raw.string(66) == "future element")
    }
    @Test func guidesComeFromTheRulers() throws {
        let d = try Desk(), e = d.editor(), c = canvas(e)
        c.down(CGPoint(x: 5, y: 300)); c.moved(c.toView(CGPoint(x: 480, y: 500)), [.command]); c.up(c.toView(CGPoint(x: 480, y: 500)))
        #expect(d.slide().guides.map(\.isVertical) == [true]); #expect(d.slide().guides[0].position == 480)
        let at = c.toView(CGPoint(x: 480, y: 900)); c.down(CGPoint(x: at.x, y: 5)); c.moved(CGPoint(x: 5, y: 5), [.command]); c.up(CGPoint(x: 5, y: 200)); #expect(d.slide().guides.isEmpty)
    }
    @Test func drawsPathsAndLines() throws {
        let d = try Desk(), e = d.editor(), c = canvas(e); e.tool = .pen
        for p in [CGPoint(x: 200, y: 200), CGPoint(x: 600, y: 200), CGPoint(x: 400, y: 500)] { c.down(c.toView(p)); c.up(c.toView(p)) }
        c.down(c.toView(CGPoint(x: 200, y: 200)))
        var s = d.slide().elements.last!; #expect(s.isPathClosed && s.path.count == 3); #expect(s.frame == ProRect(200, 200, 400, 300)); #expect(e.tool == .select)
        e.tool = .freehand; c.down(c.toView(CGPoint(x: 100, y: 800))); for i in 1...40 { c.moved(c.toView(CGPoint(x: 100 + Double(i) * 20, y: 800 + sin(Double(i) / 5) * 100))) }; c.up(.zero)
        s = d.slide().elements.last!; #expect(!s.isPathClosed && s.path.count > 3 && s.path.count < 30); #expect(abs(s.frame.width - 800) < 5)
        e.insertLine(); e.commit(); let end = e.elements.last!.onSlide(1, 0.5)
        c.pull(from: end, to: CGPoint(x: 1500, y: 900)); s = d.slide().elements.last!
        #expect(s.isLine); #expect(s.onSlide(s.path[1].x, s.path[1].y).distance(CGPoint(x: 1500, y: 900)) < 1.5)
    }
    @Test func editsPoints() throws {
        let d = try Desk(), e = d.editor(), c = canvas(e); e.insert([solidShape(ProRect(400, 200, 400, 300))], "a"); e.commit(); let id = e.elements.last!.id
        e.tool = .points(id); c.pull(from: CGPoint(x: 800, y: 200), to: CGPoint(x: 1000, y: 100))
        var s = d.slide().element(id)!; #expect(s.shape == .custom); #expect(s.frame == ProRect(400, 100, 600, 400)); #expect(s.onSlide(s.path[0].x, s.path[0].y).distance(CGPoint(x: 400, y: 200)) < 0.5)
        c.down(c.toView(CGPoint(x: 400, y: 350)), clicks: 2); #expect(d.slide().element(id)!.path.count == 5)
        _ = c.press(51); #expect(d.slide().element(id)!.path.count == 4)
        c.down(c.toView(CGPoint(x: 400, y: 500)), clicks: 2); s = d.slide().element(id)!; let curved = s.path.filter(\.isCurved).count; #expect(curved == 1)
    }
    @Test func typingKeepsStylesAndIsOneStep() throws {
        let d = try Desk(), e = d.editor(), c = canvas(e), id = e.elements[0].id; e.beginTyping(id); c.refresh(); let t = try #require(e.typing)
        t.view.setSelectedRange(NSRange(location: 0, length: 7)); e.style("Colour") { $0[.foregroundColor] = NSColor(srgbRed: 1, green: 0, blue: 0, alpha: 1) }
        t.view.setSelectedRange(NSRange(location: t.view.string.utf16.count, length: 0)); t.view.insertText(" and far", replacementRange: NSRange(location: NSNotFound, length: 0))
        e.endTyping()
        let r = RichText.parse(d.slide().element(id)!.rtf); #expect(r.string == "Morning light\nover the hills and far")
        #expect(ProColor(r.attribute(.foregroundColor, at: 2, effectiveRange: nil) as! NSColor) == ProColor(1, 0, 0)); #expect(ProColor(r.attribute(.foregroundColor, at: 12, effectiveRange: nil) as! NSColor) == .white)
        #expect((r.attribute(.font, at: 30, effectiveRange: nil) as! NSFont).pointSize == 96); #expect(d.slide().element(id)!.raw.string(66) == "future element")
        d.doc.undo.undo(); #expect(RichText.plain(d.slide().element(id)!) == "Morning light\nover the hills"); #expect(!d.doc.undo.canUndo)
    }
    @Test func pictures() async throws {
        let d = try Desk(), e = d.editor(), c = canvas(e); c.options.showsGrid = true
        e.insertShape(.star(points: 5, inner: 0.4), name: "Star"); e.commit(); e.applySelected("r") { $0.rotation = 20; $0.frame.x = 1300; $0.frame.y = 60 }; e.commit()
        await photograph("canvas", CGSize(width: 1000, height: 640), Holder(view: c))
    }
}
func solidShape(_ f: ProRect) -> ProElement { ProElement.shape("Shape", frame: f) }
struct Holder: NSViewRepresentable { let view: NSView; func makeNSView(context: Context) -> NSView { view }; func updateNSView(_ v: NSView, context: Context) {} }
