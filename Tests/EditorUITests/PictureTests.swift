import AppKit
import SwiftUI
import Testing
import Core
import ProFormat
import Render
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
    @Test func inspectors() async throws {
        let d = try Desk(slides: 3), e = rich(d), main = e.elements.first { $0.name == "Main" }!, star = e.elements.first { $0.name == "Star" }!
        await photograph("i-slide", CGSize(width: 292, height: 900), ScrollView { SlideInspector(editor: e).padding(DS.Space.l) })
        e.selection = [main.id]
        await photograph("i-text", CGSize(width: 292, height: 1100), ScrollView { TextInspector(editor: e).padding(DS.Space.l) })
        e.applySelected("Prepare") { $0.textShadowEnabled = true; $0.lineBackground.isEnabled = true; $0.scroller.isEnabled = true; $0.lineTransform = .replaceReturns }
        e.style("List", paragraphs: true) { TextStyle.setList(.decimal, start: 3, &$0) }; e.style("Outline") { $0[.strokeWidth] = -3.0; $0[.proFill] = ProTextFill.gradient(ProGradient(stops: [.init(.white, 0), .init(ProColor(0.3, 0.7, 1), 1)]), acrossSlide: false) }; e.commit()
        await photograph("i-text-all", CGSize(width: 292, height: 1950), ScrollView { TextInspector(editor: e).padding(DS.Space.l) })
        e.selection = [star.id]
        await photograph("i-shape", CGSize(width: 292, height: 1500), ScrollView { ShapeInspector(editor: e).padding(DS.Space.l) })
        await photograph("i-build", CGSize(width: 292, height: 560), ScrollView { BuildInspector(editor: e).padding(DS.Space.l) })
        #expect(e.elements.count == 3)
    }
    @Test func modes() async throws {
        let d = try Desk(slides: 3); d.context.documents.selectedCues = [d.doc.content.cues[1].id]
        await photograph("edit", CGSize(width: 1280, height: 760), EditMode(d.context))
        await photograph("edit-narrow", CGSize(width: 860, height: 600), EditMode(d.context))
        await photograph("reflow", CGSize(width: 1000, height: 760), ReflowMode(d.context))
        await photograph("quick", CGSize(width: 302, height: 620), QuickStylePanel(QuickStyleModel(d.context, d.doc)))
        await photograph("options", CGSize(width: 268, height: 330), CanvasSettings(editor: d.editor()))
        d.context.documents.current = nil
        await photograph("edit-empty", CGSize(width: 900, height: 500), EditMode(d.context)); await photograph("reflow-empty", CGSize(width: 900, height: 500), ReflowMode(d.context))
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
