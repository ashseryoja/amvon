import AppKit
import SwiftUI
import Testing
import Core
import ProFormat
import Render
@testable import EditorUI

/// One row that is too wide pushes the whole inspector over its margins.
@Suite @MainActor struct InspectorWidth {
    /// The narrowest panel, less its margins and the scroll bar that is always there when a mouse is connected.
    static let room = 270 - 2 * DS.Space.l - NSScroller.scrollerWidth(for: .regular, scrollerStyle: .legacy)
    private func fits(_ name: String, _ v: some View) { let w = NSHostingController(rootView: v).sizeThatFits(in: CGSize(width: Self.room, height: 10_000)).width; #expect(w <= Self.room + 0.5, "\(name)") }
    @Test func everyRowFitsTheNarrowestPanel() throws {
        let d = try Desk(slides: 3), e = d.editor(), main = e.elements[0].id
        fits("slide", SlideInspector(editor: e)); fits("transition", BuildInspector(editor: e))
        e.selection = [main]; fits("text", TextInspector(editor: e)); fits("shape", ShapeInspector(editor: e)); fits("builds", BuildInspector(editor: e))
        e.fit { $0.fills = true }; fits("text that fills its box", TextInspector(editor: e))
        e.applySelected("Prepare") { $0.textShadowEnabled = true; $0.shadowEnabled = true; $0.strokeEnabled = true; $0.lineBackground.isEnabled = true; $0.scroller.isEnabled = true; $0.lineTransform = .replaceReturns; $0.buildIn = ProBuild(); $0.buildOut = ProBuild(); $0.feather.isEnabled = true; $0.fillEnabled = true; $0.fillGradient = ProGradient(stops: [.init(.white, 0), .init(ProColor(0.3, 0.7, 1), 1)]) }
        e.style("Outline") { $0[.strokeWidth] = -3.0; $0[.proFill] = ProTextFill.gradient(ProGradient(stops: [.init(.white, 0), .init(ProColor(0.3, 0.7, 1), 1)]), acrossSlide: false) }; e.commit()
        fits("text with everything on", TextInspector(editor: e)); fits("shape with everything on", ShapeInspector(editor: e)); fits("builds in and out", BuildInspector(editor: e))
        e.selection = Set(e.elements.map(\.id)); fits("several texts", TextInspector(editor: e)); fits("several shapes", ShapeInspector(editor: e)); fits("several builds", BuildInspector(editor: e))
    }
}
