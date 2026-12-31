import SwiftUI
import Core
import Render

extension StageLayoutSpec.Content {
    @MainActor func title(_ ws: Workspace) -> String {
        switch self {
        case .text(let s): s.isEmpty ? "Text" : "Text: \(s)"; case .currentSlideText: "Words now"; case .nextSlideText: "Words next"; case .currentSlideImage: "Slide now"; case .nextSlideImage: "Slide next"
        case .currentNotes: "Notes now"; case .nextNotes: "Notes next"; case .clock: "Clock"; case .timer(let id): "Timer: \(ws.timers.items.first { $0.id == id }?.name ?? "missing")"
        case .videoCountdown: "Video time left"; case .audioCountdown: "Audio time left"; case .stageMessage: "Stage message"; case .screenPreview(let id): "Screen: \(ws.screens.items.first { $0.id == id }?.name ?? "missing")"
        case .groupName: "Group name"; case .slideCount: "Slide number"; case .presentationName: "Presentation name"; case .chordChart: "Chord chart"; case .timecode: "Timecode"; case .captureStatus: "Recording status"
        }
    }
    var showsWords: Bool { switch self { case .currentSlideImage, .nextSlideImage, .screenPreview, .chordChart: false; default: true } }
    static let groups: [(String, [Self])] = [("Slides", [.currentSlideText, .nextSlideText, .currentSlideImage, .nextSlideImage, .currentNotes, .nextNotes]), ("About the song", [.groupName, .slideCount, .presentationName, .chordChart]),
                                             ("Time", [.clock, .videoCountdown, .audioCountdown, .timecode]), ("Other", [.captureStatus])]
}
/// Everything a box can show, as menu items.
struct StageContentMenu: View {
    let ws: Workspace, current: StageLayoutSpec.Content?, pick: (StageLayoutSpec.Content) -> Void
    var body: some View {
        ForEach(StageLayoutSpec.Content.groups, id: \.0) { g in
            Section(g.0) {
                ForEach(g.1, id: \.self) { c in item(c) }
                if g.0 == "Time" { ForEach(ws.timers.items) { t in item(.timer(t.id)) } }
                if g.0 == "Other" { ForEach(ws.screens.items.filter { !$0.isStage }) { s in item(.screenPreview(s.id)) }; if case .text = current { item(current!) } else { Button("Typed text") { pick(.text("Text")) } } }
            }
        }
    }
    @ViewBuilder private func item(_ c: StageLayoutSpec.Content) -> some View { if current == nil { Button(c.title(ws)) { pick(c) } } else { Tick(c.title(ws), c == current) { pick(c) } } }
}
