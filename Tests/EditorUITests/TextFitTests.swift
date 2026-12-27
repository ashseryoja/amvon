import AppKit
import SwiftUI
import Testing
import Core
import ProFormat
@testable import Render
@testable import EditorUI

/// The flexible size of a text: fixed, or filling its box between two limits.
@Suite(.serialized) @MainActor struct FlexibleSizes {
    private let short = "Hi", long = String(repeating: "Morning light over the hills ", count: 12)
    private func text(_ s: String, _ f: TextFit) -> ProElement { var e = box("Main", s, ProRect(100, 100, 1600, 400), size: 60); f.put(in: &e); return e }

    @Test func fillsBetweenItsLimits() {
        // Fixed: always the same, and what does not fit is cut off.
        for s in [short, long] { #expect(TextFit.shown(text(s, .init(fills: false, size: 120))) == 120) }
        #expect(RichText.overflows(text(long, .init(fills: false, size: 120))) && !RichText.overflows(text(short, .init(fills: false, size: 120))))
        // No limits: as big as the box allows, for few words and for many.
        let a = text(short, .init(fills: true, size: 60)), b = text(long, .init(fills: true, size: 60))
        #expect(TextFit.shown(a) > 250 && TextFit.shown(b) < 80 && TextFit.shown(b) > 40); for e in [a, b] { let l = TextLayout(e); #expect(l.height <= l.area.height && l.height > l.area.height * 0.75) }
        // Only a biggest size, only a smallest one, both.
        #expect(TextFit.shown(text(short, .init(fills: true, size: 60, largest: 100))) == 100); #expect(abs(TextFit.shown(text(long, .init(fills: true, size: 60, largest: 100))) - TextFit.shown(b)) < 1)
        #expect(abs(TextFit.shown(text(short, .init(fills: true, size: 60, smallest: 90))) - TextFit.shown(a)) < 2); let tight = text(long, .init(fills: true, size: 60, smallest: 90)); #expect(TextFit.shown(tight) == 90 && RichText.overflows(tight))
        let both = TextFit(fills: true, size: 60, smallest: 30, largest: 100); #expect(TextFit.shown(text(short, both)) == 100); #expect(abs(TextFit.shown(text(long, both)) - TextFit.shown(b)) < 1 && !RichText.overflows(text(long, both)))
        let held = text(long, .init(fills: true, size: 60, smallest: 80, largest: 100)); #expect(abs(TextFit.shown(held) - 80) < 0.01 && RichText.overflows(held)); #expect(abs(TextFit.shown(text(long, .init(fills: true, size: 60, smallest: 100, largest: 100))) - 100) < 0.01)
    }
    @Test func asProPresenterKeepsIt() throws {
        let cases: [(TextFit, ProElement.Scaling, Double)] = [(.init(fills: false, size: 72), .none, 72), (.init(fills: true, size: 60, largest: 105), .fontDown, 105), (.init(fills: true, size: 60, smallest: 40), .fontUp, 40), (.init(fills: true, size: 60), .fontBoth, 60), (.init(fills: true, size: 60, smallest: 40, largest: 105), .fontDown, 105)]
        for (f, mode, size) in cases {
            let e = text(long, f); #expect(e.textScaling == mode && TextFit(e).size == size && e.raw.string(66) == "future element", "\(f)")
            let back = TextFit(ProElement(raw: try WireMessage(data: e.raw.encoded()))); #expect(back.fills == f.fills && back.smallest == f.smallest && back.largest == f.largest && back.size == size, "\(f)")
            #expect((e.smallestText != nil) == (f.smallest != nil && f.largest != nil), "only two limits need a field of our own")
        }
        // Going back leaves nothing behind, and an unchanged size changes nothing.
        var e = text(short, cases[4].0); TextFit.edit(&e) { $0.fills = false }; #expect(e.smallestText == nil && e.textScaling == .none && TextFit(e).size == 105); let was = e; TextFit.edit(&e) { _ in }; TextFit(e).put(in: &e); #expect(e == was)
        var g = e; g.textScaling = .container; TextFit.edit(&g) { $0.size = 50 }; #expect(g.textScaling == .container && g.fontSize == 50)
        // Empty text keeps the size for what will be typed.
        var empty = text("", .init(fills: true, size: 60, largest: 88)); #expect(TextFit(empty).largest == 88); TextFit.edit(&empty) { $0.setLargest(44) }; #expect(empty.fontSize == 44)
    }
    @Test func limitsNeverCross() {
        var f = TextFit(fills: true, size: 60, smallest: 40, largest: 100); f.setSmallest(120); #expect(f.smallest == 120 && f.largest == 120); f.setLargest(30); #expect(f.smallest == 30 && f.largest == 30); f.setLargest(nil); #expect(f.smallest == 30 && f.largest == nil); f.setSmallest(nil); #expect(f == TextFit(fills: true, size: 60))
        #expect(LimitField.read(" 72,5 ", isOptional: true) == .some(72.5)); #expect(LimitField.read("", isOptional: true) == .some(nil)); #expect(LimitField.read("", isOptional: false) == nil); #expect(LimitField.read("big", isOptional: true) == nil); #expect(LimitField.read("0", isOptional: true) == .some(1)); #expect(LimitField.read("99999", isOptional: true) == .some(2000))
        #expect(LimitSlider.size(at: 0, isLargest: false) == nil && LimitSlider.size(at: 1, isLargest: true) == nil && LimitSlider.size(at: 0, isLargest: true) == 10 && LimitSlider.size(at: 0.5, isLargest: false) == 155 && LimitSlider.size(at: 9, isLargest: true) == nil)
    }
    @Test func lettersOfSeveralSizes() {
        let t = NSMutableAttributedString(string: "Big\nsmall", attributes: RichText.attributes(font: "Helvetica Neue", size: 100, color: .white)); t.addAttribute(.font, value: NSFont(name: "Helvetica Neue", size: 50)!, range: NSRange(location: 4, length: 5))
        var e = box("Main", "", ProRect(0, 0, 1600, 900)); RichText.store(t, in: &e); #expect(!TextFit(e).isEven && TextFit(e).size == 100)
        func sizes() -> [Double] { var o: [Double] = []; RichText.styled(e).enumerateAttribute(.font, in: NSRange(location: 0, length: 9)) { f, _, _ in o.append((f as! NSFont).pointSize) }; return o }
        TextFit.edit(&e) { $0.fills = true; $0.setLargest(80) }; #expect(sizes() == [80, 40]); TextFit.edit(&e) { $0.setSmallest(60) }; #expect(sizes() == [80, 40]); TextFit.edit(&e) { $0.fills = false }; #expect(sizes() == [80, 40])
        TextFit.edit(&e) { $0.size = 70; $0.isEven = true }; #expect(sizes() == [70])
    }
    @Test func inTheEditor() throws {
        let d = try Desk(), e = d.editor(), id = e.elements[0].id, before = d.doc.content; e.selection = [id]
        e.fit { $0.fills = true }; #expect(d.slide().elements[0].textScaling == .fontBoth && d.doc.undo.undoActionName == "Text size"); e.fit { $0.setLargest(150) }; e.fit { $0.setSmallest(70) }
        var f = TextFit(d.slide().elements[0]); #expect(f.smallest == 70 && f.largest == 150 && d.slide().elements[0].raw.string(66) == "future element")
        for _ in 0..<3 { d.doc.undo.undo() }; #expect(d.doc.content == before); e.reload()
        // Several boxes, each from its own size.
        e.selection = Set(e.elements.map(\.id)); e.fit { $0.fills = true; $0.setLargest($0.size) }; #expect(d.slide().elements.map { TextFit($0).largest } == [96, 48])
        // What was typed is kept, and chosen letters are changed alone.
        e.selection = [id]; e.beginTyping(id, selectAll: true); let t = try #require(e.typing); t.view.insertText("New words", replacementRange: NSRange(location: 0, length: t.view.textStorage!.length)); #expect(!t.isPart); t.view.setSelectedRange(NSRange(location: 0, length: 3)); #expect(t.isPart)
        e.fit { $0.setLargest(80) }; #expect(e.typing == nil && RichText.plain(d.slide().elements[0]) == "New words" && TextFit(d.slide().elements[0]).largest == 80)
        e.applySelected("x") { $0.textScaling = .container; SlideEditor.settle(&$0) }; let low = d.slide().elements[0].frame.height; e.fit { $0.size = 160; $0.isEven = true }; f = TextFit(d.slide().elements[0]); #expect(!f.fills && f.size == 160 && d.slide().elements[0].frame.height > low * 1.5)
    }
    @Test func onAllSlidesAtOnce() throws {
        let d = try Desk(slides: 3), m = QuickStyleModel(d.context, d.doc); m.whole = true; m.box = "Main"
        m.fit { $0.fills = true; $0.setLargest(130) }; #expect((0..<3).allSatisfy { i in let f = TextFit(d.slide(i).elements[0]); return f.fills && f.largest == 130 && TextFit(d.slide(i).elements[1]).size == 48 }); d.doc.undo.undo(); #expect(TextFit(d.slide(2).elements[0]) == TextFit(fills: false, size: 96))
    }
    @Test func aStyleBringsItsLimits() throws {
        var style = ProSlide(size: ProSize(1920, 1080)); style.elements = [text("Style", .init(fills: true, size: 60, smallest: 50, largest: 110))]; style.elements[0].id = newProID()
        var song = style; song.elements = [box("Main", long, ProRect(0, 0, 500, 100), size: 30)]
        let e = Theming.apply(style, to: song).elements[0]; #expect(TextFit(e).smallest == 50 && TextFit(e).largest == 110 && RichText.plain(e) == long)
        // Another style without limits takes them away again. Bible verses always have to fit.
        style.elements[0] = text("Style", .init(fills: false, size: 70)); #expect(Theming.apply(style, to: Theming.apply(style, to: song)).elements[0].smallestText == nil)
        style.elements[0] = text("Style", .init(fills: true, size: 60, smallest: 100, largest: 110)); #expect(!RichText.overflows(Theming.fit(style, to: song).elements[0]) && Theming.fit(style, to: song).elements[0].smallestText == nil)
    }
    @Test func onStageLayouts() throws {
        var b = StageLayoutSpec.Box(.currentSlideText, frame: ProRect(0, 0, 900, 300)); #expect(TextFit(b).fills && TextFit(b).largest == 80 && TextFit(b).smallest == nil)
        for f in [TextFit(fills: true, size: 80), .init(fills: true, size: 80, smallest: 40), .init(fills: true, size: 80, smallest: 40, largest: 120), .init(fills: true, size: 80, largest: 90), .init(fills: false, size: 70)] {
            f.put(in: &b); let back = TextFit(try JSONDecoder().decode(StageLayoutSpec.Box.self, from: JSONEncoder().encode(b))); #expect(back.fills == f.fills && back.smallest == f.smallest && back.largest == f.largest && (f.fills || back.size == 70), "\(f)")
        }
        // Layouts from before.
        var old = try #require(JSONSerialization.jsonObject(with: JSONEncoder().encode(StageLayoutSpec.Box(.clock, frame: ProRect(0, 0, 9, 9)))) as? [String: Any]); old["growsText"] = nil; old["smallest"] = nil; #expect(try JSONDecoder().decode(StageLayoutSpec.Box.self, from: JSONSerialization.data(withJSONObject: old)).fitsText)
    }
    @Test func proPresenterReadsIt() throws {
        guard FileManager.default.fileExists(atPath: "/Applications/ProPresenter.app") else { return }
        let d = try Desk(), e = d.editor(); d.doc.edit("Known fields only") { p in for i in p.cues.indices { p.cues[i].raw.set(88, nil); var s = p.cues[i].slide!; s.raw.set(77, nil); s.elements = s.elements.map { var e = $0; e.raw.set(66, nil); return e }; p.cues[i].slide = s } }; e.reload()
        e.selection = Set(e.elements.map(\.id)); e.fit { $0.fills = true; $0.setLargest(120); $0.setSmallest(40) }; #expect(d.slide().elements.allSatisfy { $0.smallestText == 40 })
        let u = d.root.appendingPathComponent("Limits.pro"); try d.doc.content.encoded().write(to: u)
        let r = Process(), o = Pipe(); r.executableURL = URL(fileURLWithPath: "/usr/bin/python3"); r.arguments = ["-I", URL(fileURLWithPath: #filePath).deletingLastPathComponent().appendingPathComponent("../../scripts/check-format").path, u.path]; r.standardOutput = o; r.standardError = o; try r.run(); let t = String(decoding: o.fileHandleForReading.readDataToEndOfFile(), as: UTF8.self); r.waitUntilExit(); #expect(r.terminationStatus == 0, "\(t.suffix(400))")
    }
    @Test func pictures() async throws {
        for (n, f, now, ok) in [("fit-fixed", TextFit(fills: false, size: 105), 105.0, false), ("fit-open", .init(fills: true, size: 105), 212, true), ("fit-max", .init(fills: true, size: 105, largest: 105), 84, true), ("fit-both", .init(fills: true, size: 105, smallest: 60, largest: 140), 97, true)] { await photograph(n, CGSize(width: 252, height: 130), TextFitFields(f, shown: now, fits: ok) { _ in }.padding(DS.Space.l)) }
    }
}

/// Whole slides from the pasteboard, such as verses copied on the Bible page.
@Suite(.serialized) @MainActor struct PastedSlides {
    @Test func theyComeInBehindTheOpenSlide() throws {
        let d = try Desk(slides: 3), e = d.editor(), board = NSPasteboard(name: .init("amvon-test-\(UUID())")), before = d.doc.content; e.board = board; defer { board.releaseGlobally() }
        let clip = try #require(SlideClip(["John 3:16", "John 3:17"].map { t in var c = ProCue.blank(size: ProSize(1920, 1080)), s = c.slide!; s.elements = [box("Verse", t, ProRect(0, 0, 900, 300))]; c.slide = s; c.isScripture = true; c.label = ProLabel(t); return c }, name: "John 3")); clip.write(to: board)
        #expect(canvas(e).press(9, .control)); let cues = d.doc.content.groups[0].cueIDs.compactMap(d.doc.content.cue); #expect(cues.count == 4 && cues[1].isScripture && cues[2].isScripture && !cues[3].isScripture); #expect(cues[1].label?.text == "John 3:16" && e.slideID == cues[1].id && e.slides[1].name == "John 3:16"); #expect(cues[1].id != clip.cues[0].id)
        #expect(d.doc.undo.undoActionName == "Paste slides"); d.doc.undo.undo(); #expect(d.doc.content == before); e.reload()
        // A copied slide goes the same way, with everything on it. Objects are still pasted as objects.
        e.copySlide(d.doc.content.cues[0].id); e.show(d.doc.content.cues[2].id); e.pasteSlides(); let id = try #require(d.doc.content.groups[1].cueIDs.last), last = try #require(d.doc.content.cue(id)); #expect(last.raw.string(88) == "future cue" && last.slide?.elements.count == 2 && last.id != d.doc.content.cues[0].id)
        e.selection = [e.elements[0].id]; e.copy(); let n = d.doc.content.cues.count; e.paste(); e.commit(); #expect(d.doc.content.cues.count == n && e.elements.count == 3)
        // Where there is only one slide, the words come in as a text.
        clip.write(to: board); var kept: ProSlide?; let one = SlideEditor(d.context, SingleHost("Prop", ProSlide(size: ProSize(1920, 1080))) { kept = $0 }, slide: "single"); one.board = board; one.paste(); one.commit(); #expect(kept?.elements.count == 1 && RichText.plain(kept!.elements[0]) == "John 3:16\n\nJohn 3:17")
    }
}
