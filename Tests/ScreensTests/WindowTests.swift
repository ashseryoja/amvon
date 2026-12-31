import AppKit
import DragRig
import SwiftUI
import Testing
import ProFormat
@testable import Core
@testable import Render
@testable import Screens

/// The window for screens, Looks, stage layouts and masks: what is changed there is taken back there.
@Suite(.serialized) @MainActor struct WindowTests {
    private func settle(_ hub: UndoHub) { hub.lists.endEvent() }
    private func undo(_ m: ScreensModel) { m.undo.undoLists(); settle(m.undo) }

    // MARK: Undo
    @Test func aDeletedScreenComesBackWithItsPlaceInEveryLook() throws {
        let m = try Sample.model(), ws = m.context.workspace, screens = ws.screens.items, looks = ws.looks.items, song = try #require(m.context.documents.current), id = screens[1].id
        m.looks.editLive { $0.screens[id]?.layers = [.slide] }; settle(m.undo); let live = m.context.live.editedLook
        m.screen = id; m.delete(ws.screens.items[1]); settle(m.undo); #expect(ws.screens[id: id] == nil && ws.looks.items.allSatisfy { $0.screens[id] == nil } && m.context.live.editedLook?.screens[id] == nil); #expect(m.screen == screens[0].id)
        #expect(m.context.ui.notices.current?.text == "Deleted “Side screens”."); m.context.ui.notices.current?.action?(); settle(m.undo)
        #expect(ws.screens.items == screens && ws.looks.items == looks && m.context.live.editedLook == live); undo(m); #expect(m.context.live.editedLook == nil)
        #expect(!song.undo.canUndo && !song.undo.canRedo, "the open song is never touched")
    }
    @Test func whatSomebodySeesIsAskedAbout() throws {
        let m = try Sample.model(), ws = m.context.workspace, stage = ws.screens.items.first { $0.isStage }!; m.context.live.audienceEnabled = true; m.outputs.apply(); let wall = ws.screens.items[0]
        m.delete(wall); #expect(ws.screens[id: wall.id] != nil && m.asking?.name == "Main wall"); m.asking?.run(); #expect(ws.screens[id: wall.id] == nil); m.asking = nil
        m.delete(stage); #expect(m.asking == nil && ws.screens[id: stage.id] == nil, "not on air: it goes at once")
    }
    @Test func aNewScreenIsOneStep() throws {
        let m = try Sample.model(), before = m.context.workspace.screens.items; m.addScreen(isStage: false, to: .ndi(.usual, name: m.freeSignalName()), arrangement: .grid(rows: 1, columns: 3)); settle(m.undo)
        #expect(m.context.workspace.screens.items.last?.name == "NDI signal" && m.context.workspace.screens.items.last?.outputs.count == 3); undo(m); #expect(m.context.workspace.screens.items == before && !m.undo.lists.canUndo)
    }
    @Test func changesOnAirAreTakenBackOnlyWhileTheirLookIsOnAir() throws {
        let m = try Sample.model(), ws = m.context.workspace, l = m.looks, id = ws.screens.items[0].id, other = ws.looks.items[1].id
        l.editLive { $0.screens[id]?.layers = [] }; settle(m.undo); l.saveLive(); settle(m.undo); #expect(!l.isEdited && ws.looks.items[0].screen(id).layers.isEmpty)
        undo(m); #expect(l.isEdited && !ws.looks.items[0].screen(id).layers.isEmpty, "saving is taken back, the change stays"); undo(m); #expect(!l.isEdited)
        l.editLive { $0.screens[id]?.layers = [] }; settle(m.undo); l.use(other); undo(m); #expect(m.context.live.lookID == other && !l.isEdited, "another Look is on air now: nothing jumps on the screens")
        let new = l.saveLive(as: "Talk"); settle(m.undo); #expect(l.preset?.name == "Talk 2" && m.context.live.lookID == new); undo(m); #expect(l.presets.count == 2 && m.context.live.lookID == other)
        m.look = .saved(other); m.delete(ws.looks.items[1]); settle(m.undo); #expect(m.look == .saved(ws.looks.items[0].id) && l.presets.count == 1 && m.context.look.id == other); m.delete(ws.looks.items[0]); #expect(l.presets.count == 1); undo(m); #expect(l.presets.count == 2 && !l.isEdited)
    }
    @Test func layoutsAndMasksAreTakenBack() throws {
        let m = try Sample.model(), ws = m.context.workspace, all = ws.stageLayouts.items; m.layout = all[2].id; m.delete(all[2]); settle(m.undo); #expect(ws.stageLayouts.items.count == 2 && m.layout == all[1].id); undo(m); #expect(ws.stageLayouts.items == all)
        for w in [10.0, 20, 30] { m.layouts.change(all[0].id) { $0.boxes[0].frame.x = w }; settle(m.undo) }; undo(m); #expect(ws.stageLayouts.items == all, "one drag is one step")
        let mask = m.masks.add(MaskSpec(name: "Wall", slide: MaskArt.empty(ProSize(1920, 1080)).raw.encoded())); settle(m.undo); m.masks.rename(mask, "Round"); settle(m.undo); undo(m); #expect(ws.masks.items[0].name == "Wall"); undo(m); #expect(ws.masks.items.isEmpty)
    }

    // MARK: Corners
    @Test func aCornerStartsWhereItIsAndHoldsOnToTheEdge() {
        let room = CGSize(width: 400, height: 200), c = [ProSize(0.1, 0), ProSize(0, 0), ProSize(0, 0), ProSize(0, 0)]
        #expect(CornerMath.moved(c, 0, by: CGSize(width: 40, height: 20), in: room, snap: 5)[0] == ProSize(0.2, 0.1)); #expect(CornerMath.moved(c, 0, by: CGSize(width: -36, height: 4), in: room, snap: 5)[0] == ProSize(0, 0)); #expect(CornerMath.moved(c, 0, by: CGSize(width: -36, height: 4), in: room, snap: 0)[0].width > 0)
        #expect(CornerMath.moved(c, 2, by: CGSize(width: -400, height: 50), in: room, snap: 5)[2] == ProSize(-0.45, 0), "it stays in its quarter"); #expect(CornerMath.moved([], 1, by: CGSize(width: -40, height: 0), in: room, snap: 5) == [ProSize(0, 0), ProSize(-0.1, 0), ProSize(0, 0), ProSize(0, 0)])
        #expect(CornerMath.points(c, in: room) == [CGPoint(x: 40, y: 0), CGPoint(x: 400, y: 0), CGPoint(x: 400, y: 200), CGPoint(x: 0, y: 200)])
    }

    // MARK: In the window itself
    private func rig(_ section: ScreensSection) throws -> (ScreensModel, InputRig) { let m = try Sample.model(); m.section = section; return (m, InputRig(ScreensWindow(model: m), CGSize(width: 1000, height: 680))) }
    @Test func aTypedNameStaysWithItsLookWhenAnotherIsClicked() async throws {
        let (m, d) = try rig(.looks), ws = m.context.workspace; await d.rest(300); defer { d.close() }
        m.look = .saved(ws.looks.items[0].id); await d.rest(); let f = try #require(d.all(EntryField.self).first { $0.stringValue == "Songs" }); f.beginTyping(); (d.window.firstResponder as? NSTextView)?.insertText("Hymns", replacementRange: NSRange(location: 0, length: 5))
        m.look = .saved(ws.looks.items[1].id); await d.rest(200); #expect(ws.looks.items.map(\.name) == ["Hymns", "Talk"]); #expect(d.all(EntryField.self).contains { $0.stringValue == "Talk" })
        d.undo(); await d.rest(); #expect(ws.looks.items.map(\.name) == ["Songs", "Talk"], "⌘Z in this window")
    }
    @Test func theListHasTheKeysOnceItIsClicked() async throws {
        let (m, d) = try rig(.stage), all = m.context.workspace.stageLayouts.items; await d.rest(300); defer { d.close() }
        await d.click(120, 113); #expect(m.layout == all[0].id); await d.key(125); #expect(m.layout == all[1].id); await d.key(125); await d.key(125); #expect(m.layout == all[2].id); await d.key(51)
        #expect(m.context.workspace.stageLayouts.items.map(\.id) == [all[0].id, all[1].id] && m.layout == all[1].id); d.undo(); await d.rest(); #expect(m.context.workspace.stageLayouts.items == all)
    }
    @Test func theWindowKeepsTheLookItWasOn() async throws {
        let (m, d) = try rig(.looks), id = m.context.workspace.looks.items[1].id; await d.rest(300); defer { d.close() }
        m.look = .saved(id); m.section = .masks; await d.rest(); m.section = .looks; await d.rest(); #expect(m.look == .saved(id) && d.all(EntryField.self).contains { $0.stringValue == "Talk" })
    }
}
