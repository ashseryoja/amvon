import AppKit
import SwiftUI
import Testing
import Core
import ProFormat
import Render
@testable import EditorUI

/// A throw-away workspace with one invented presentation.
@MainActor final class Desk {
    let context: AppContext, doc: PresentationDocument, root: URL
    init(slides: Int = 2) throws {
        root = FileManager.default.temporaryDirectory.appendingPathComponent("amvon-editor-\(UUID().uuidString)")
        context = AppContext(workspace: Workspace(root: root))
        doc = try context.documents.create(named: "Sample", in: context.workspace.libraries[0])
        let words = ["Morning light\nover the hills", "Rivers run slowly\nto the open sea", "Stars above us\nshine all night"]
        doc.edit("Fill") { p in
            p.cues = []; var a = ProGroup(name: "Verse 1", color: ProColor(0.13, 0.55, 0.60)), b = ProGroup(name: "Chorus", color: ProColor(0.82, 0.42, 0.20))
            for i in 0..<slides {
                var c = ProCue.blank(size: ProSize(1920, 1080)), s = c.slide!
                s.drawsBackground = true; s.background = ProColor(0.05, 0.10, 0.16)
                s.elements = [box("Main", words[i % 3], ProRect(160, 340, 1600, 300), size: 96), box("Translation", "second line \(i + 1)", ProRect(160, 700, 1600, 120), size: 48)]
                s.raw.set(77, string: "future slide"); c.slide = s; c.raw.set(88, string: "future cue")
                p.cues.append(c); if i < 2 { a.cueIDs.append(c.id) } else { b.cueIDs.append(c.id) }
            }
            p.groups = slides > 2 ? [a, b] : [a]
        }
        doc.undo.removeAllActions(); context.documents.current = doc
    }
    deinit { try? FileManager.default.removeItem(at: root) }
    func editor(_ slide: Int = 0) -> SlideEditor { SlideEditor(context, DocumentHost(doc), slide: doc.content.cues[slide].id) }
    func slide(_ i: Int = 0) -> ProSlide { doc.content.cues[i].slide! }
}
func box(_ name: String, _ text: String, _ f: ProRect, size: Double = 60) -> ProElement {
    var e = ProElement(name: name, frame: f, rtf: NSAttributedString(string: text, attributes: RichText.attributes(font: "Helvetica Neue", size: size, color: .white)).rtfData)
    e.raw.set(4, int: 2); e.raw.set(66, string: "future element"); return e
}
@MainActor func canvas(_ e: SlideEditor, _ size: CGSize = CGSize(width: 1000, height: 640)) -> CanvasView {
    let v = CanvasView(e, options: CanvasOptions(UserDefaults(suiteName: "amvon.tests.\(UUID().uuidString)")!)); v.setFrameSize(size); return v
}
extension CanvasView {
    /// One drag in slide coordinates, with a stop on the way like a real one.
    func pull(from a: CGPoint, to b: CGPoint, _ m: NSEvent.ModifierFlags = [.command]) {
        down(toView(a)); moved(toView(CGPoint(x: (a.x + b.x) / 2, y: (a.y + b.y) / 2)), m); moved(toView(b), m); up(toView(b), m)
    }
}

/// Pictures for looking at, made only when AMVON_PICTURES names a folder.
@MainActor func photograph<V: View>(_ name: String, _ size: CGSize, _ view: V) async {
    guard let dir = ProcessInfo.processInfo.environment["AMVON_PICTURES"] else { return }
    let host = NSHostingView(rootView: view.frame(width: size.width, height: size.height).background(DS.panel).tint(.white).foregroundStyle(DS.ink).font(DS.body).preferredColorScheme(.dark))
    let w = NSWindow(contentRect: CGRect(origin: .zero, size: size), styleMask: [.borderless], backing: .buffered, defer: false)
    w.appearance = NSAppearance(named: .darkAqua); w.backgroundColor = .black; w.contentView = host; w.setContentSize(size)
    host.layoutSubtreeIfNeeded(); try? await Task.sleep(for: .milliseconds(450)); host.layoutSubtreeIfNeeded(); w.displayIfNeeded()
    guard let rep = host.bitmapImageRepForCachingDisplay(in: host.bounds) else { return }
    host.cacheDisplay(in: host.bounds, to: rep)
    try? FileManager.default.createDirectory(atPath: dir, withIntermediateDirectories: true)
    try? rep.representation(using: .png, properties: [:])?.write(to: URL(fileURLWithPath: dir).appendingPathComponent(name + ".png"))
    w.contentView = nil
}
