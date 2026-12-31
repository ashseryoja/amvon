import AppKit
import SwiftUI
import Testing
import Core
import ProFormat
@testable import Render
@testable import EditorUI

/// Every view is built and laid out once with invented content. With AMVON_PICTURES set, also as pictures to look at.
@MainActor @Suite(.serialized) struct Pictures {
    private func rich(_ d: Desk) -> SlideEditor {
        let e = d.editor()
        e.apply("Prepare") { s in
            var star = ProElement.shape("Star", frame: ProRect(1500, 60, 260, 260)); star.setShape(.star(points: 5, inner: 0.4)); star.fillGradient = ProGradient(stops: [.init(ProColor(1, 0.8, 0.3), 0), .init(ProColor(0.9, 0.3, 0.1), 1)]); star.strokeEnabled = true; star.strokeWidth = 6; star.shadowEnabled = true; star.feather.isEnabled = true; star.feather.radius = 0.1
            star.buildIn = ProBuild(); star.visibility = ProVisibility(); star.visibility?.conditions = [.video(.isRunning)]
            s.elements.insert(star, at: 0); s.elements[1].buildIn = ProBuild()
        }
        e.commit(); return e
    }
    /// Opens or folds the rarer properties for a picture.
    private func unfold(_ on: Bool) { for t in ["Spacing and margins", "Lines", "Scrolling", "Live text", "Shape", "Soft edge", "Visibility", "Size of all slides", "Default transition"] { UserDefaults.standard.set(on ? true : nil, forKey: MoreGroup<EmptyView>.key(t)) } }
    @Test func inspectors() async throws {
        unfold(false); defer { unfold(false) }
        let d = try Desk(slides: 3), e = rich(d), main = e.elements.first { $0.name == "Main" }!, star = e.elements.first { $0.name == "Star" }!
        await photograph("i-slide", CGSize(width: 292, height: 900), ScrollView { SlideInspector(editor: e).padding(DS.Space.l) })
        e.selection = [main.id]
        await photograph("i-text", CGSize(width: 292, height: 1100), ScrollView { TextInspector(editor: e).padding(DS.Space.l) })
        for w in [292.0, 270] { await photograph("i-column-\(Int(w))", CGSize(width: w, height: 700), InspectorColumn(editor: e)) }
        e.selection = [star.id]; await photograph("i-shape-folded", CGSize(width: 292, height: 1000), ScrollView { ShapeInspector(editor: e).padding(DS.Space.l) }); e.selection = [main.id]
        unfold(true); e.applySelected("Prepare") { $0.textShadowEnabled = true; $0.lineBackground.isEnabled = true; $0.scroller.isEnabled = true; $0.lineTransform = .replaceReturns }
        e.style("List", paragraphs: true) { TextStyle.setList(.decimal, start: 3, &$0) }; e.style("Outline") { $0[.strokeWidth] = -3.0; $0[.proFill] = ProTextFill.gradient(ProGradient(stops: [.init(.white, 0), .init(ProColor(0.3, 0.7, 1), 1)]), acrossSlide: false) }; e.commit()
        await photograph("i-text-all", CGSize(width: 292, height: 1950), ScrollView { TextInspector(editor: e).padding(DS.Space.l) })
        e.selection = [star.id]
        await photograph("i-shape", CGSize(width: 292, height: 1500), ScrollView { ShapeInspector(editor: e).padding(DS.Space.l) })
        await photograph("i-build", CGSize(width: 292, height: 560), ScrollView { BuildInspector(editor: e).padding(DS.Space.l) })
        #expect(e.elements.count == 3)
    }
    @Test func pickersAndRareControls() async throws {
        unfold(true); defer { unfold(false) }
        let d = try Desk(slides: 3), e = rich(d), main = e.elements.first { $0.name == "Main" }!, star = e.elements.first { $0.name == "Star" }!
        await photograph("p-colour", CGSize(width: 260, height: 420), ColorEditor(color: ProColor(0.2, 0.55, 0.9, 0.8), alpha: true) { _ in })
        await photograph("p-font", CGSize(width: 280, height: 420), FontMenu(current: "Helvetica Neue") { _ in })
        d.context.workspace.timers.items = [TimerSpec(name: "Countdown", kind: .countdown(seconds: 300))]
        let file = d.root.appendingPathComponent("hills.png"); try e.host.slides[0].slide.picture(640).write(to: file)
        e.selection = [star.id]; MediaControls.put(file, e); e.applySelected("Prepare") { x in var m = x.fillMedia!; m.scaling = .fit; m.crop = ProInsets(left: 0.1, right: 0, top: 0, bottom: 0.2); x.fill(with: m); x.setShape(.rounded(0.1))
            x.visibility = ProVisibility(); x.visibility?.mode = .any; x.visibility?.conditions = [.element(id: main.id, name: "Main", hasText: true), .timer(id: d.context.workspace.timers.items[0].id.uuidString, name: "Countdown", .hasTimeLeft), .recording(true), .videoInput(index: 0, true)] }; e.commit()
        #expect(e.selected.first?.fillMedia?.url != nil)
        await photograph("i-media", CGSize(width: 292, height: 1650), ScrollView { ShapeInspector(editor: e).padding(DS.Space.l) })
        e.selection = [main.id]; e.applySelected("Live") { $0.textLink = LinkKind.clock.link() }; e.commit()
        await photograph("i-live", CGSize(width: 292, height: 240), LinkControls(editor: e).padding(DS.Space.l))
        e.selection = [star.id]; e.applySelected("Lock", includingLocked: true) { $0.isLocked = true }; await photograph("i-locked", CGSize(width: 292, height: 560), InspectorColumn(editor: e, tab: .shape)); e.applySelected("Lock", includingLocked: true) { $0.isLocked = false }
        e.selection = [main.id, star.id]; await photograph("i-many", CGSize(width: 292, height: 560), InspectorColumn(editor: e))
        await photograph("canvas-media", CGSize(width: 900, height: 560), EditorPanes(editor: e))
    }
    @Test func modes() async throws {
        let d = try Desk(slides: 3); d.context.documents.selectedCues = [d.doc.content.cues[1].id]
        await photograph("edit", CGSize(width: 1280, height: 760), EditMode(d.context))
        await photograph("edit-narrow", CGSize(width: 860, height: 600), EditMode(d.context))
        await photograph("quick", CGSize(width: 302, height: 620), QuickStylePanel(QuickStyleModel(d.context, d.doc)))
        await photograph("options", CGSize(width: 268, height: 330), CanvasSettings(editor: d.editor()))
        d.context.documents.current = nil
        await photograph("edit-empty", CGSize(width: 900, height: 500), EditMode(d.context))
        #expect(d.doc.content.cues.count == 3)
    }
    @Test func themes() async throws {
        let d = try Desk()
        await photograph("themes-empty", CGSize(width: 1000, height: 640), ThemeWindow(d.context))
        let s = ThemeStore(d.context.workspace); #expect(s.create("Quiet evening") == "Quiet evening"); #expect(s.create("Bright morning") != nil)
        await photograph("themes", CGSize(width: 1000, height: 640), ThemeWindow(d.context))
        await photograph("theme-choice", CGSize(width: 316, height: 420), ThemeChoice(context: d.context) { _, _ in })
        #expect(s.names.count == 2)
    }
}
private extension ProSlide {
    @MainActor func picture(_ w: Double) -> Data { NSBitmapImageRep(cgImage: SlideRenderer().image(self, pixels: CGSize(width: w, height: w * size.height / size.width))!).representation(using: .png, properties: [:])! }
}
