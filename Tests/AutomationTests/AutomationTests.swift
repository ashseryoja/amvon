import AppKit
import Testing
import ProFormat
@testable import Automation
@testable import Core
@testable import Render

@Test @MainActor func moduleHasTitle() { #expect(!AutomationModule.title.isEmpty) }

@MainActor func temporaryContext() -> AppContext { AppContext(workspace: Workspace(root: FileManager.default.temporaryDirectory.appendingPathComponent("amvon-automation-\(UUID())"))) }
/// A presentation with `texts.count` slides in one group, open in the app.
@MainActor func sample(_ c: AppContext, _ texts: [String] = ["First words", "Second words", "Third words"], name: String = "Sample") throws -> PresentationDocument {
    let d = try c.documents.create(named: name, in: c.workspace.libraries[0])
    d.edit("Fill") { p in
        p.cues = texts.map { t in
            var cue = ProCue.blank(size: ProSize(1920, 1080))
            cue.slide?.elements = [ProElement(name: "Text", frame: ProRect(0, 0, 1920, 1080), rtf: NSAttributedString(string: t, attributes: RichText.attributes(font: "Helvetica", size: 90, color: .white)).rtfData)]
            return cue
        }
        p.groups[0].cueIDs = p.cues.map(\.id)
    }
    try d.save(); c.documents.current = d
    return d
}
/// Waits for something that happens on other queues, without a fixed sleep.
@MainActor func until(_ seconds: Double = 5, _ what: () -> Bool) async -> Bool {
    let end = Date().addingTimeInterval(seconds)
    while Date() < end { if what() { return true }; try? await Task.sleep(for: .milliseconds(5)) }
    return what()
}
