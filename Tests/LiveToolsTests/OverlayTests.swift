import AppKit
import Testing
import ProFormat
@testable import Core
@testable import Render
@testable import LiveTools

@MainActor @Suite struct Props {
    func prop(_ b: Bench, clear: Double? = nil) -> UUID {
        var p = PropSpec(name: "Prop", slide: PropArt.text("Hello", on: ProSize(1920, 1080)).raw.encoded()); p.autoClearAfter = clear; b.ws.props.items.append(p); return p.id
    }
    @Test func severalAtOnceAndOneAtATime() {
        let b = Bench(), x = prop(b), y = prop(b)
        _ = b.run(.prop(x, on: true)); _ = b.run(.prop(y, on: true)); _ = b.run(.prop(x, on: true)); #expect(b.live.props == [x, y])
        _ = b.run(.prop(x, on: false)); #expect(b.live.props == [y])
        b.tools.settings.config.onePropAtATime = true; _ = b.run(.prop(x, on: true)); #expect(b.live.props == [x])
        b.live.clear(.props); #expect(b.live.props.isEmpty); _ = b.run(.prop(UUID(), on: true)); #expect(b.live.props.isEmpty)
    }
    @Test func clearsByItself() {
        let b = Bench(), x = prop(b, clear: 5), y = prop(b)
        _ = b.run(.prop(x, on: true)); _ = b.run(.prop(y, on: true)); b.pass(4); _ = b.run(.prop(x, on: true)); b.pass(4); #expect(b.live.props == [x, y]); b.pass(1); #expect(b.live.props == [y])
    }
    @Test func textKeepsItsStyleAndDraws() throws {
        var s = PropArt.text("One", on: ProSize(1920, 1080)), e = s.elements[0]
        PropArt.setFont(&e, family: "Georgia", size: 90, bold: true); PropArt.setColor(&e, ProColor(1, 0, 0)); PropArt.setAlignment(&e, .left)
        PropArt.setText(&e, ""); PropArt.setText(&e, "Two\nlines")
        let st = PropArt.style(e)
        #expect(RichText.plain(e) == "Two\nlines"); #expect(st.family == "Georgia"); #expect(st.size == 90); #expect(st.bold); #expect(st.color == ProColor(1, 0, 0)); #expect(st.alignment == .left)
        #expect(e.fontName == "Georgia-Bold"); #expect(e.fontSize == 90); #expect(e.alignment == .left)
        s.elements = [e]; let again = PropArt.slide(s.raw.encoded()); #expect(again == s)
        let img = try #require(SlideRenderer().image(again, pixels: CGSize(width: 192, height: 108)))
        #expect(!again.drawsBackground); #expect(NSBitmapImageRep(cgImage: img).colorAt(x: 0, y: 0)?.alphaComponent == 0)
    }
    @Test func placesAndShapes() {
        let size = ProSize(1920, 1080)
        for k in PropArt.Shape.allCases { #expect(PropArt.shapeKind(PropArt.shape(k, on: size).elements[0]) == k) }
        let e = PropArt.shape(.ellipse, on: size).elements[0], w = e.frame.width, h = e.frame.height
        #expect(PropArt.place(e, .topLeading, on: size).frame == ProRect(54, 54, w, h)); #expect(PropArt.place(e, .bottomTrailing, on: size).frame == ProRect(1920 - w - 54, 1080 - h - 54, w, h)); #expect(PropArt.place(e, .center, on: size).frame.x == ((1920 - w) / 2).rounded())
    }
    @Test func picturesKeepProportions() throws {
        let url = FileManager.default.temporaryDirectory.appendingPathComponent("amvon-\(UUID()).png")
        let ctx = CGContext(data: nil, width: 400, height: 100, bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
        ctx.setFillColor(CGColor(red: 1, green: 1, blue: 1, alpha: 1)); ctx.fill(CGRect(x: 0, y: 0, width: 400, height: 100))
        try NSBitmapImageRep(cgImage: ctx.makeImage()!).representation(using: .png, properties: [:])!.write(to: url); defer { try? FileManager.default.removeItem(at: url) }
        let s = try #require(PropArt.image(url, on: ProSize(1920, 1080))), f = s.elements[0].frame
        #expect(f.width == 400); #expect(f.height == 100); #expect(s.elements[0].fillMedia?.url == url); #expect(PropArt.image(URL(fileURLWithPath: "/nothing.png"), on: ProSize(1920, 1080)) == nil)
    }
    @Test func copiesASlideWithoutItsBackground() {
        var s = PropArt.text("Song", on: ProSize(1920, 1080)); s.drawsBackground = true; s.notesRTF = Data([1])
        let c = PropArt.copy(s, withBackground: false); #expect(!c.drawsBackground); #expect(c.notesRTF == nil); #expect(c.elements == s.elements); #expect(c.id != s.id); #expect(PropArt.copy(s, withBackground: true).drawsBackground)
    }
    @Test func linksToTimersAndClock() {
        let b = Bench(), id = b.add(.countdown(seconds: 90)); var e = PropArt.text("x", on: ProSize(1920, 1080)).elements[0]
        PropArt.setLink(&e, .timer(id), timers: b.ws.timers.items); #expect(PropArt.link(e, timers: b.ws.timers.items) == .timer(id)); #expect(LiveValues(b.context).text(e)?.string == "1:30")
        PropArt.setLink(&e, .clock, timers: []); #expect(PropArt.link(e, timers: []) == .clock); #expect(e.raw.messages(6).count == 1)
        PropArt.setLink(&e, .none, timers: []); #expect(PropArt.link(e, timers: []) == .none); #expect(LiveValues(b.context).text(e) == nil)
    }
}

@MainActor @Suite struct TimerOnTheScreen {
    func digits(_ b: Bench) -> String? { b.live.shownTimer.flatMap { t in t.slide.elements.first(where: TimerArt.isTimer) }.flatMap { LiveValues(b.context).text($0)?.string } }

    @Test func oneAtATimeAndIndependentOfRunning() {
        let b = Bench(), x = b.add(.countdown(seconds: 300)), y = b.add(.elapsed(from: 0, to: nil))
        #expect(b.run(.showTimer(x, on: true))); #expect(b.live.shownTimer?.id == x); #expect(digits(b) == "5:00"); #expect(b.engine.run(x).phase == .idle); #expect(b.live.isActive(.timers))
        _ = b.run(.timer(x, .start)); b.pass(2); #expect(digits(b) == "4:58"); #expect(b.run(.adjustTimer(x, by: 60))); #expect(digits(b) == "5:58")
        _ = b.run(.showTimer(y, on: true)); #expect(b.live.shownTimer?.id == y); #expect(digits(b) == "0:00"); #expect(b.engine.run(x).phase == .running)
        _ = b.run(.showTimer(x, on: false)); #expect(b.live.shownTimer?.id == y, "hiding another one leaves this one alone")
        _ = b.run(.clear(.timers)); #expect(b.live.shownTimer == nil); #expect(b.engine.run(x).phase == .running, "leaving the screen does not stop a timer")
        _ = b.run(.showTimer(x, on: true)); _ = b.run(.clearAll); #expect(b.live.shownTimer == nil)
        #expect(!b.run(.showTimer(UUID(), on: true))); #expect(!b.run(.adjustTimer(UUID(), by: 1))); #expect(b.tools.problems.items.count == 2)
    }
    @Test func aTimeOfDayRunsAsSoonAsItIsShown() {
        let b = Bench(), id = b.add(.until(secondsFromMidnight: 10.5 * 3600)); #expect(b.text(id) == "")
        _ = b.run(.showTimer(id, on: true)); #expect(digits(b) == "30:00"); b.pass(1); #expect(digits(b) == "29:59")
    }
    @Test func followsItsLookAndLeavesWithTheTimer() throws {
        let b = Bench(), id = b.add(.countdown(seconds: 300)); _ = b.run(.showTimer(id, on: true)); let first = try #require(b.live.shownTimer)
        b.pass(1); #expect(b.live.shownTimer == first, "a second is no reason to make the slide again")
        var s = TimerArt.slide(b.tools.settings.config.timerLook, on: ProSize(1920, 1080)); #expect(s == TimerArt.slide(TimerLook(), on: ProSize(1920, 1080)))
        PropArt.setColor(&s.elements[0], ProColor(1, 0, 0)); s.elements[0].frame.y = 10; b.tools.settings.config.timerLook.slide = s.raw.encoded(); b.engine.update()
        let now = try #require(b.live.shownTimer?.slide.elements.first); #expect(PropArt.style(now).color == ProColor(1, 0, 0)); #expect(now.frame.y == 10); #expect(digits(b) == "5:00")
        b.ws.timers.items[0].name = "Renamed"; b.engine.update(); #expect(digits(b) == "5:00")
        b.ws.timers.items = []; b.engine.update(); #expect(b.live.shownTimer == nil)
    }
    @Test func theSlideEditorCannotLoseTheTime() throws {
        let size = ProSize(1920, 1080), t = TimerSpec(name: "T", kind: .countdown(seconds: 5)), timers = [t]
        func shows(_ s: ProSlide) -> Int { var l = TimerLook(); l.slide = TimerArt.repaired(s).raw.encoded(); return TimerArt.slide(l, for: t, on: size).elements.filter { PropArt.link($0, timers: timers) == .timer(t.id) }.count }
        #expect(shows(TimerArt.standard(on: size)) == 1); #expect(shows(ProSlide(size: size)) == 1); #expect(shows(PropArt.text("Words", on: size)) == 1); #expect(shows(PropArt.shape(.ellipse, on: size)) == 1)
        var named = PropArt.text("Words", on: size); PropArt.setLink(&named.elements[0], .timer(t.id), timers: timers); named.elements.insert(PropArt.text("Starts in", on: size).elements[0], at: 0); #expect(shows(named) == 1)
        #expect(RichText.plain(TimerArt.shown(TimerArt.standard(on: size), "12:00").elements[0]) == "12:00")
    }
    /// The whole way: from the click to light on the screen.
    @Test func isDrawnOverTheSlides() throws {
        let b = Bench(), id = b.add(.countdown(seconds: 300)), screen = b.ws.screens.items[0].id, out = OutputCompositor(context: b.context, screenID: screen)
        out.resize(to: CGSize(width: 480, height: 270), scale: 1); let frames = try #require(FrameRenderer(out.root, size: CGSize(width: 480, height: 270)))
        func light() throws -> Double {
            out.refresh(animated: false); let image = try #require(frames.image(at: CACurrentMediaTime() + 2))
            let c = CGContext(data: nil, width: 480, height: 270, bitsPerComponent: 8, bytesPerRow: 480 * 4, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
            c.draw(image, in: CGRect(x: 0, y: 0, width: 480, height: 270))
            let p = try #require(c.data).assumingMemoryBound(to: UInt8.self); return Double((0..<(480 * 270)).filter { p[$0 * 4] > 180 }.count) / Double(480 * 270)
        }
        #expect(try light() == 0); _ = b.run(.showTimer(id, on: true)); let bright = try light(); #expect(bright > 0.02, "\(bright)")
        for i in b.ws.looks.items.indices { b.ws.looks.items[i].screens[screen] = { var s = LookSpec.Screen(); s.layers.remove(.timers); return s }() }; #expect(try light() == 0, "a look can leave timers out")
    }
}
@MainActor @Suite struct TimersInFiles {
    func text(_ id: UUID, _ format: (inout WireMessage) -> Void, colors: [(Double, ProColor)] = []) -> ProElement {
        var e = PropArt.text("stored", on: ProSize(1920, 1080)).elements[0], m = WireMessage()
        m.edit([3]) { t in t.edit([1]) { $0.set(1, string: id.uuidString) }; t.set(2, string: "Timer 1"); t.edit([3], format); t.set(5, messages: colors.map { at, c in var x = WireMessage(); x.set(1, double: at); x.set(2, message: c.raw); return x }) }
        e.raw.set(6, messages: [m]); return e
    }
    @Test func theFormatOfTheFileWins() {
        let b = Bench(), id = b.add(.countdown(seconds: 60)), v = LiveValues(b.context)
        // What every timer text in ProPresenter starts with: two digits for minutes and seconds.
        let usual = text(id) { $0.set(2, int: 2); $0.set(3, int: 2) }; #expect(v.text(usual)?.string == "01:00"); #expect(b.text(id) == "1:00")
        _ = b.run(.timer(id, .start)); b.pass(1); #expect(v.text(usual)?.string == "00:59")
        #expect(v.text(text(UUID()) { $0.set(2, int: 2); $0.set(3, int: 2) })?.string == "00:59", "found by name")
        b.ws.timers.items = []; b.engine.update(); #expect(v.text(usual) == nil, "a timer nobody has leaves the stored words")
    }
    @Test func everyPartOfAFormat() {
        func f(_ s: Double, _ h: Int, _ m: Int, _ sec: Int, _ ms: Int = 0, underMinute: Bool = false) -> String? { var x = WireMessage(); for (n, v) in [(1, h), (2, m), (3, sec), (4, ms)] where v != 0 { x.set(n, int: v) }; if underMinute { x.set(7, int: 1) }; return LiveValues.time(s, format: x) }
        #expect(f(3725, 2, 2, 2) == "01:02:05"); #expect(f(3725, 1, 1, 1) == "1:02:05"); #expect(f(3725, 0, 2, 2) == "62:05"); #expect(f(65, 0, 0, 1) == "65"); #expect(f(65, 3, 2, 2) == "01:05"); #expect(f(3665, 3, 2, 2) == "1:01:05")
        #expect(f(5, 3, 3, 1) == "5"); #expect(f(5, 0, 1, 2) == "0:05"); #expect(f(0, 3, 3, 3) == "0"); #expect(f(-65, 0, 2, 2) == "-01:05"); #expect(f(0, 0, 0, 0) == nil)
        #expect(f(9.4, 0, 0, 1, 1) == "9.4"); #expect(f(75.4, 0, 1, 2, 1, underMinute: true) == "1:15"); #expect(f(15.4, 0, 1, 2, 1, underMinute: true) == "0:15.4")
    }
    @Test func tenthsOnlyWhileSomethingShowsThem() {
        let b = Bench(), id = b.add(.countdown(seconds: 60)); _ = b.run(.timer(id, .start)); b.pass(0.35); #expect(b.live.timerSeconds[id] == 60)
        var s = ProSlide(size: ProSize(1920, 1080)); s.elements = [text(id) { $0.set(2, int: 2); $0.set(3, int: 2); $0.set(4, int: 1) }]; b.live.slide = LiveSlide(document: nil, cueID: "x", slide: s)
        b.engine.update(); #expect(b.live.timerSeconds[id] == 59.7); #expect(LiveValues(b.context).text(s.elements[0])?.string == "00:59.7"); #expect(b.text(id) == "1:00")
    }
    @Test func coloursOfTheFile() {
        let b = Bench(), id = b.add(.countdown(seconds: 60)), red = ProColor(1, 0, 0), e = text(id, { $0.set(2, int: 2); $0.set(3, int: 2) }, colors: [(30, .white), (10, red)])
        func color() -> NSColor? { LiveValues(b.context).text(e)?.attribute(.foregroundColor, at: 0, effectiveRange: nil) as? NSColor }
        _ = b.run(.timer(id, .start)); b.pass(55); #expect(color().map(ProColor.init) == red)
    }
    /// An action in a song from another computer brings what its timer counts.
    @Test func aSongBringsItsTimer() throws {
        let b = Bench(), other = Bench(), id = other.add(.countdown(seconds: 90), overrun: true); other.ws.timers.items[0].name = "Welcome"
        let d = try b.context.documents.create(named: "Song", in: b.ws.libraries[0]), a = try #require(ProAction(.timer(id, .start), in: other.context)), more = try #require(ProAction(.adjustTimer(id, by: 30), in: other.context))
        d.edit("Add") { $0.cues[0].actions += [a, more] }
        #expect(b.context.commands.show(cue: d.content.cues[0].id, in: d)); #expect(b.ws.timers.items.map(\.name) == ["Welcome"]); #expect(b.ws.timers.items[0].kind == .countdown(seconds: 90) && b.ws.timers.items[0].allowsOverrun); #expect(b.ws.timers.items[0].id == id)
        b.engine.update(); #expect(b.engine.run(id).phase == .running); #expect(b.text(id) == "2:00")
        _ = b.context.commands.show(cue: d.content.cues[0].id, in: d); #expect(b.ws.timers.items.count == 1)
    }
}
@MainActor @Suite struct TimerTextsOfProPresenter {
    /// As ProPresenter writes it: no words at all, only how they would look, and a pattern for the time.
    func element(_ id: UUID, _ pattern: String? = "${timer}") -> ProElement {
        var e = PropArt.text("x", on: ProSize(1920, 1080)).elements[0]
        RichText.store(NSAttributedString(), in: &e, emptyStyle: RichText.attributes(font: "Impact", size: 265, color: ProColor(1, 0, 0)))
        var m = WireMessage(); m.edit([3]) { t in t.edit([1]) { $0.set(1, string: id.uuidString) }; t.set(2, string: "Timer 1"); t.edit([3]) { $0.set(2, int: 2); $0.set(3, int: 2) }; t.set(4, string: pattern) }
        e.textLink = m; return e
    }
    @Test func keepsTheStyleOfAnEmptyText() throws {
        let b = Bench(), id = b.add(.countdown(seconds: 60)), v = LiveValues(b.context), t = try #require(v.text(element(id)))
        #expect(t.string == "01:00"); let f = try #require(t.attribute(.font, at: 0, effectiveRange: nil) as? NSFont)
        #expect(f.fontName == "Impact" && f.pointSize == 265); #expect((t.attribute(.foregroundColor, at: 0, effectiveRange: nil) as? NSColor).map(ProColor.init) == ProColor(1, 0, 0))
    }
    @Test func wordsAroundTheTime() {
        let b = Bench(), id = b.add(.countdown(seconds: 60)), v = LiveValues(b.context); func s(_ p: String?) -> String? { v.text(element(id, p))?.string }
        #expect(s("Starts in ${timer}!") == "Starts in 01:00!"); #expect(s(nil) == "01:00"); #expect(s("") == "01:00"); #expect(s("no place") == "01:00"); #expect(s("$1 ${timer}") == "$1 01:00")
    }
    @Test func picturesOfTheSlideShowTheTime() {
        let b = Bench(), id = b.add(.countdown(seconds: 60)), v = LiveValues(b.context); var s = ProSlide(size: ProSize(1920, 1080)); s.elements = [element(id), PropArt.text("Words", on: ProSize(1920, 1080)).elements[0]]
        #expect(v.withTimers(s).elements.map(RichText.plain) == ["01:00", "Words"]); #expect(RichText.baseAttributes(v.withTimers(s).elements[0])[.font] as? NSFont == NSFont(name: "Impact", size: 265))
        _ = b.run(.timer(id, .start)); b.pass(5); #expect(v.withTimers(s).elements.map(RichText.plain) == ["00:55", "Words"]); #expect(RichText.plain(s.elements[0]).isEmpty)
        b.ws.timers.items = []; b.engine.update(); #expect(v.withTimers(s) == s); let plain = PropArt.text("Words", on: ProSize(1920, 1080)); #expect(v.withTimers(plain) == plain)
    }
}
