import AppKit
import Testing
import Core
import ProFormat
import Render
@testable import EditorUI

/// Every property the inspectors write is read back from the bytes of the file, beside fields this app does not know.
@Suite(.serialized) @MainActor struct Properties {
    typealias A = TextStyle.Attributes
    /// Saves, opens the bytes again and returns the first text box.
    private func reopen(_ d: Desk) throws -> (slide: ProSlide, main: ProElement, p: ProPresentation) {
        let p = try ProPresentation(data: d.doc.content.encoded()), s = p.cues[0].slide!
        #expect(p.cues[0].raw.string(88) == "future cue"); #expect(s.raw.string(77) == "future slide")
        #expect(s.elements.filter { $0.raw.string(66) == "future element" }.count == 2)
        return (s, s.elements.first { $0.name == "Main" }!, p)
    }

    @Test func objectProperties() throws {
        let red = ProColor(1, 0, 0, 0.5), shadow = ProShadow(angle: 200, offset: 9, blur: 12, opacity: 0.4, color: ProColor(0, 0, 1))
        let grad = ProGradient(angle: 45, stops: [.init(red, 0), .init(.white, 0.25), .init(.black, 1)])
        let media: ProMedia = { var m = ProMedia(url: URL(fileURLWithPath: "/tmp/none/picture.jpg"), content: .image); m.scaling = .fit; m.alignment = 3; m.blursEdges = true; m.flippedHorizontally = true; m.crop = ProInsets(left: 0.1, right: 0.2, top: 0, bottom: 0.3); return m }()
        let vis: ProVisibility = { var v = ProVisibility(); v.mode = .any; v.conditions = [.element(id: "A", name: "a", hasText: false), .timer(id: "B", name: "b", .hasEnded), .video(.isLooping), .audio(.isStopped), .recording(false), .videoInput(index: 1, true)]; return v }()
        let list: [(String, (inout ProElement) -> Void, (ProElement) -> Bool)] = [
            ("frame", { $0.setFrame(ProRect(10.5, 20, 300, 400)) }, { $0.frame == ProRect(10.5, 20, 300, 400) }),
            ("rotation", { $0.rotation = 33 }, { $0.rotation == 33 }), ("opacity", { $0.opacity = 0.4 }, { $0.opacity == 0.4 }),
            ("mirror", { $0.flippedHorizontally = true; $0.flippedVertically = true }, { $0.flippedHorizontally && $0.flippedVertically }),
            ("locks", { $0.isLocked = true; $0.isHidden = true; $0.isAspectLocked = true }, { $0.isLocked && $0.isHidden && $0.isAspectLocked }),
            ("colour", { $0.fillEnabled = true; $0.fill(with: red) }, { $0.fillEnabled && $0.fillColor == red && $0.fillGradient == nil && $0.fillMedia == nil }),
            ("gradient", { $0.fillGradient = grad }, { $0.fillGradient?.stops.map(\.position) == [0, 0.25, 1] && $0.fillGradient?.angle == 45 && $0.fillColor == nil }),
            ("media", { $0.fill(with: media) }, { let m = $0.fillMedia; return m?.scaling == .fit && m?.alignment == 3 && m?.blursEdges == true && m?.flippedHorizontally == true && m?.crop == ProInsets(left: 0.1, right: 0.2, top: 0, bottom: 0.3) && $0.fillGradient == nil }),
            ("outline", { $0.strokeEnabled = true; $0.strokeWidth = 7; $0.strokeColor = red; $0.strokeStyle = 2 }, { $0.strokeEnabled && $0.strokeWidth == 7 && $0.strokeColor == red && $0.strokeStyle == 2 }),
            ("shadow", { $0.shadowEnabled = true; $0.shadow = shadow }, { $0.shadowEnabled && $0.shadow == shadow }),
            ("soft edge", { $0.feather.isEnabled = true; $0.feather.radius = 0.35; $0.feather.style = .outside }, { $0.feather.isEnabled && $0.feather.radius == 0.35 && $0.feather.style == .outside }),
            ("star", { $0.setShape(.star(points: 7, inner: 0.3)) }, { $0.shape == .star(points: 7, inner: 0.3) && $0.path.count == 14 }),
            ("corners", { $0.setShape(.rounded(0.2)) }, { $0.shape == .rounded(0.2) }),
            ("visibility", { $0.visibility = vis }, { $0.visibility == vis }),
            ("text shadow", { $0.textShadowEnabled = true; $0.textShadow = shadow }, { $0.textShadowEnabled && $0.textShadow == shadow }),
            ("vertical", { $0.verticalAlignment = .bottom }, { $0.verticalAlignment == .bottom }), ("scaling", { $0.textScaling = .fontBoth }, { $0.textScaling == .fontBoth }),
            ("lines", { $0.lineTransform = .replaceReturns; $0.lineDelimiter = " / " }, { $0.lineTransform == .replaceReturns && $0.lineDelimiter == " / " }),
            ("margins", { $0.margins = ProInsets(left: 1, right: 2, top: 3, bottom: 4) }, { $0.margins == ProInsets(left: 1, right: 2, top: 3, bottom: 4) }),
            ("bar", { $0.lineBackground.isEnabled = true; $0.lineBackground.style = .longestLine; $0.lineBackground.addedWidth = 20; $0.lineBackground.shiftY = -4 }, { let b = $0.lineBackground; return b.isEnabled && b.style == .longestLine && b.addedWidth == 20 && b.shiftY == -4 }),
            ("scrolling", { $0.scroller = { var s = ProScroller(); s.isEnabled = true; s.direction = .up; s.rate = 0.8; s.repeats = true; s.gap = 0.4; s.startsOffScreen = true; s.fadeStart = 0.1; s.fadeEnd = 0.2; return s }() }, { let s = $0.scroller; return s.isEnabled && s.direction == .up && s.rate == 0.8 && s.repeats && s.gap == 0.4 && s.startsOffScreen && s.fadeStart == 0.1 && s.fadeEnd == 0.2 }),
            ("name", { $0.name = "Главный" }, { $0.name == "Главный" }),
        ]
        for (name, set, check) in list {
            let d = try Desk(), e = d.editor(); e.selection = [e.elements[0].id]; let words = RichText.plain(e.elements[0]), before = d.doc.content
            e.applySelected(name, includingLocked: true, set); e.commit()
            let p = try ProPresentation(data: d.doc.content.encoded()), x = p.cues[0].slide!.elements[0]
            #expect(check(x), "\(name) is not read back"); #expect(RichText.plain(x) == words && x.raw.string(66) == "future element", "\(name) lost something")
            d.doc.undo.undo(); #expect(d.doc.content == before, "\(name) does not undo in one step"); #expect(!d.doc.undo.canUndo)
        }
    }

    @Test func textProperties() throws {
        let grad = ProTextFill.gradient(ProGradient(angle: 10, stops: [.init(.white, 0), .init(ProColor(1, 0, 0), 1)]), acrossSlide: true)
        let list: [(String, (inout A) -> Void, (A) -> Bool)] = [
            ("family", { TextStyle.setFamily("Georgia", &$0) }, { TextStyle.family($0) == "Georgia" && TextStyle.font($0).pointSize == 96 }),
            ("size", { TextStyle.setSize(120, &$0) }, { TextStyle.font($0).pointSize == 120 }), ("bold", { TextStyle.set(.boldFontMask, true, &$0) }, { TextStyle.has(.boldFontMask, $0) }), ("italic", { TextStyle.set(.italicFontMask, true, &$0) }, { TextStyle.has(.italicFontMask, $0) }),
            ("underline", { $0[.underlineStyle] = 1 }, { $0[.underlineStyle] as? Int == 1 }), ("strikethrough", { $0[.strikethroughStyle] = 1 }, { $0[.strikethroughStyle] as? Int == 1 }),
            ("colour", { $0[.foregroundColor] = ProColor(0.2, 0.4, 0.6).ns }, { ($0[.foregroundColor] as? NSColor).map { ProColor($0).looks(like: ProColor(0.2, 0.4, 0.6)) } == true }),
            ("gradient", { $0[.proFill] = grad }, { $0[.proFill] as? ProTextFill == grad }), ("cut out", { $0[.proFill] = ProTextFill.cutOut }, { $0[.proFill] as? ProTextFill == .cutOut }),
            ("capitals", { $0[.proCaps] = 3 }, { $0[.proCaps] as? Int == 3 }), ("spacing", { $0[.kern] = 4.0 }, { $0[.kern] as? Double == 4 }),
            ("outline", { $0[.strokeWidth] = -4.0; $0[.strokeColor] = ProColor(1, 0, 0).ns }, { $0[.strokeWidth] as? Double == -4 && ($0[.strokeColor] as? NSColor).map { ProColor($0).looks(like: ProColor(1, 0, 0)) } == true }),
            ("outline only", { $0[.strokeWidth] = 4.0 }, { $0[.strokeWidth] as? Double == 4 }),
            ("alignment", { TextStyle.paragraph(&$0) { $0.alignment = .right } }, { TextStyle.paragraph($0).alignment == .right }),
            ("line height", { TextStyle.paragraph(&$0) { $0.lineHeightMultiple = 0.85 } }, { abs(TextStyle.paragraph($0).lineHeightMultiple - 0.85) < 1e-6 }),
            ("gaps", { TextStyle.paragraph(&$0) { $0.lineSpacing = 6; $0.paragraphSpacing = 12 } }, { TextStyle.paragraph($0).lineSpacing == 6 && TextStyle.paragraph($0).paragraphSpacing == 12 }),
            ("list", { TextStyle.setList(NSTextList.MarkerFormat("({decimal})"), start: 4, &$0) }, { let l = TextStyle.paragraph($0).textLists.last; return l?.markerFormat.rawValue == "({decimal})" && l?.startingItemNumber == 4 }),
        ]
        for (name, set, check) in list {
            // The whole box.
            let d = try Desk(), e = d.editor(); e.selection = [e.elements[0].id]; e.style(name, paragraphs: true, set); e.commit()
            let x = try reopen(d).main, t = RichText.styled(x); #expect(t.string == "Morning light\nover the hills")
            t.enumerateAttributes(in: t.fullRange) { a, r, _ in #expect(check(a), "\(name) is not read back at \(r)") }
            d.doc.undo.undo(); #expect(!d.doc.undo.canUndo)
        }
    }

    @Test func selectedLettersChangeAlone() throws {
        let d = try Desk(), e = d.editor(), c = canvas(e); _ = c; let id = e.elements[0].id
        e.beginTyping(id); e.typing!.view.setSelectedRange(NSRange(location: 0, length: 7))
        e.style("Colour") { $0[.foregroundColor] = ProColor(1, 0, 0).ns }; e.endTyping(); e.commit()
        let t = RichText.styled(try reopen(d).main); var r = NSRange()
        #expect(ProColor(t.attribute(.foregroundColor, at: 0, longestEffectiveRange: &r, in: t.fullRange) as! NSColor).looks(like: ProColor(1, 0, 0))); #expect(r == NSRange(location: 0, length: 7))
        #expect(ProColor(t.attribute(.foregroundColor, at: 9, effectiveRange: nil) as! NSColor).looks(like: .white))
    }

    @Test func mixedSelectionsStyleTheWordsOnly() throws {
        let d = try Desk(), e = d.editor(); e.insertShape(.ellipse, name: "Circle"); e.commit(); let circle = e.elements.last!
        e.selection = [circle.id, e.elements[0].id]; #expect(e.textAttributes.count == 1); e.style("Text size") { TextStyle.setSize(50, &$0) }; e.commit()
        #expect(e.textAttributes.allSatisfy { TextStyle.font($0).pointSize == 50 }); #expect(d.slide().element(circle.id) == circle)
        // A box that grows with its text follows a bigger size.
        e.selection = [e.elements[0].id]; e.applySelected("Grow") { $0.textScaling = .container; SlideEditor.settle(&$0) }; let h = e.elements[0].frame.height; e.style("Text size") { TextStyle.setSize(100, &$0) }; #expect(e.elements[0].frame.height > h * 1.8)
    }
    @Test func storedFieldsFollowTheText() throws {
        let d = try Desk(), e = d.editor(); e.selection = [e.elements[0].id]
        e.style("s") { TextStyle.setSize(77, &$0); $0[.foregroundColor] = ProColor(0, 1, 0).ns; TextStyle.paragraph(&$0) { $0.alignment = .left } }; e.commit()
        let x = try reopen(d).main; #expect(x.fontSize == 77); #expect(x.alignment ?? .left == .left); #expect(x.textColor?.looks(like: ProColor(0, 1, 0)) == true)
    }

    @Test func buildsKeepTheirOrder() throws {
        let d = try Desk(), e = d.editor(), ids = e.elements.map(\.id)
        e.selection = Set(ids); BuildInspector.setBuilds(e, true, true); e.selection = [ids[0]]; BuildInspector.setBuilds(e, false, true); e.commit()
        e.applySelected("b", includingLocked: true) { $0.buildIn?.transition = .init(.zoom, duration: 1.5); $0.buildIn?.start = .afterPrevious; $0.buildIn?.delay = 0.7 }; e.commit()
        var s = try reopen(d).slide; let a = s.elements[0], b = s.elements[1]
        #expect(a.buildIn?.transition.kind == .zoom && a.buildIn?.transition.duration == 1.5 && a.buildIn?.start == .afterPrevious && a.buildIn?.delay == 0.7)
        #expect(s.buildOrder == [a.buildIn!.id, b.buildIn!.id, a.buildOut!.id])
        BuildInspector.move(e, a.buildOut!.id, before: a.buildIn!.id); e.commit(); #expect(d.slide().buildOrder == [a.buildOut!.id, a.buildIn!.id, b.buildIn!.id])
        BuildInspector.setBuilds(e, true, false); e.commit(); s = try reopen(d).slide; #expect(s.elements[0].buildIn == nil); #expect(s.buildOrder == [a.buildOut!.id, b.buildIn!.id])
    }

    @Test func slideProperties() throws {
        let d = try Desk(), e = d.editor()
        e.apply("Background") { $0.drawsBackground = false; $0.background = ProColor(0.5, 0.25, 0.75) }; e.commit()
        e.apply("Transition") { $0.transition = .init(.slideUp, duration: 0.8) }; e.commit()
        e.apply("Notes") { NotesEditor.write("Remember the bridge", to: &$0) }; e.commit()
        e.apply("Guides") { $0.guides = [ProGuide(isVertical: true, position: 960)] }; e.commit()
        var r = try reopen(d); #expect(!r.slide.drawsBackground && r.slide.background == ProColor(0.5, 0.25, 0.75)); #expect(r.slide.transition == .init(.slideUp, duration: 0.8)); #expect(RichText.parse(r.slide.notesRTF).string == "Remember the bridge"); #expect(r.slide.guides.map(\.position) == [960])
        e.apply("Transition") { $0.transition = nil }; e.commit(); r = try reopen(d); #expect(r.slide.transition == nil)
        d.doc.edit("p") { $0.transition = .init(.dissolve, duration: 2) }; #expect(try reopen(d).p.transition == .init(.dissolve, duration: 2))
        d.doc.edit("p") { $0.transition = nil }; #expect(try reopen(d).p.transition == nil)
    }
    @Test func notesKeepTheirStyles() throws {
        let d = try Desk(); var s = d.slide(); let m = NSMutableAttributedString(string: "Loud here", attributes: [.font: NSFont(name: "Georgia-Bold", size: 30)!]); m.append(NSAttributedString(string: " and soft", attributes: [.font: NSFont(name: "Georgia", size: 20)!])); s.notesRTF = m.rtfData
        NotesEditor.write("Loud here! and soft", to: &s); NotesEditor.write("Loud here! and soft again", to: &s); let t = RichText.parse(s.notesRTF)
        #expect(t.string == "Loud here! and soft again"); #expect((t.attribute(.font, at: 9, effectiveRange: nil) as! NSFont).fontName == "Georgia-Bold"); #expect((t.attribute(.font, at: 22, effectiveRange: nil) as! NSFont).pointSize == 20)
        NotesEditor.write("", to: &s); #expect(s.notesRTF == nil)
    }
    @Test func resizingScalesEverything() throws {
        let d = try Desk(); d.doc.edit("Size") { SlideTools.eachSlide(&$0) { SlideTools.resize(&$0, to: ProSize(960, 540), scaling: true) } }
        let r = try reopen(d); #expect(r.slide.size == ProSize(960, 540)); #expect(r.main.frame == ProRect(80, 170, 800, 150)); #expect(TextStyle.font(RichText.styled(r.main).attributes(at: 0, effectiveRange: nil)).pointSize == 48); #expect(r.p.cues[1].slide?.size.width == 960)
        d.doc.undo.undo(); #expect(!d.doc.undo.canUndo)
    }

    @Test func everyLiveSourceIsReadBack() throws {
        for k in LinkKind.allCases {
            let d = try Desk(), e = d.editor(); e.selection = [e.elements[0].id]; let r = ProReference(id: "11111111-2222-3333-4444-555555555555", name: "Target")
            e.applySelected("Live text") { $0.textLink = k.link(target: r) }; e.commit()
            let x = try reopen(d).main; #expect(LinkKind(x) == k, "\(k)")
            if k == .timer || k == .element { #expect(ProReference(x.textLink?.message(k == .timer ? 3 : 2)) == r) }
            e.applySelected("Live text") { $0.textLink = nil }; e.commit(); #expect(try reopen(d).main.textLink == nil)
        }
        #expect(LinkKind.menu.flatMap(\.1).count == LinkKind.allCases.count)
        var odd = WireMessage(); odd.set(99, string: "future"); #expect(LinkKind(odd) == nil)
    }
}
