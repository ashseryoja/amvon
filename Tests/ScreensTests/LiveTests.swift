import AppKit
import Testing
import ProFormat
@testable import Core
@testable import Render
@testable import Screens

private func link(_ n: Int, _ f: (inout WireMessage) -> Void = { _ in }) -> WireMessage { var m = WireMessage(), v = WireMessage(); f(&v); m.set(n, message: v); return m }

@Suite(.serialized) @MainActor struct LiveContentTests {
    // MARK: Builds
    private func built() -> (ProSlide, [String]) {
        var a = colorBox(ProRect(0, 0, 600, 1080), red), b = colorBox(ProRect(660, 0, 600, 1080), green), c = colorBox(ProRect(1320, 0, 600, 1080), blue)
        a.buildIn = ProBuild(start: .onClick, transition: .init(.cut, duration: 0)); b.buildIn = ProBuild(start: .afterPrevious, delay: 1, transition: .init(.dissolve, duration: 1)); c.buildOut = ProBuild(start: .onClick, transition: .init(.cut, duration: 0))
        var s = makeSlide([a, b, c]); s.buildOrder = [a.buildIn!.id, b.buildIn!.id, c.buildOut!.id]
        return (s, [a.id, b.id, c.id])
    }
    @Test func buildScheduleCountsClicksAndTimes() {
        let (s, ids) = built(), p = BuildSchedule(s)
        #expect(p.clicks == 2 && p.events.map(\.step) == [1, 1, 2] && p.events[1].begin == 1)
        #expect(ids.map { p.isShown($0, after: 0) } == [false, false, true]); #expect(ids.map { p.isShown($0, after: 1) } == [true, true, true]); #expect(ids.map { p.isShown($0, after: 2) } == [true, true, false])
    }
    @Test func buildsRunOnClicksBeforeTheNextSlide() throws {
        let c = temporaryContext(), m = ScreensModule(); m.activate(c)
        let b = try Bench(c); b.put(built().0)
        func at(_ t: Double) throws -> [Bool] { let p = try b.pixels(after: t); return [p.at(300, 540).r > 0.9, p.at(960, 540).g > 0.9, p.at(1600, 540).b > 0.9] }
        #expect(try at(0) == [false, false, true])
        #expect(c.commands.run(.nextSlide)); b.picture.refresh(animated: true)
        #expect(try at(0.05) == [true, false, true]); #expect(near(try b.pixels(after: 1.5).at(960, 540).g, 0.5, 0.15), "halfway in"); #expect(try at(2.5) == [true, true, true])
        #expect(c.commands.run(.nextSlide)); b.picture.refresh(animated: true); #expect(try at(2.6) == [true, true, false])
        #expect(!c.commands.run(.nextSlide), "no builds left, and there is no next slide")
    }
    @Test func buildsStayUnderACommonStyle() {
        var e = textBox("Main", words("a")); e.buildIn = ProBuild(start: .onClick); let theme = makeSlide([textBox("Main", words("x", "Georgia", 100))])
        #expect(BuildSchedule(ThemeSource.shared.apply(theme, to: makeSlide([e]))).clicks == 1)
    }

    // MARK: Scrolling text
    @Test func tickerMotion() {
        var s = ProScroller(); s.isEnabled = true; s.repeats = true; s.gap = 0.1; s.startsOffScreen = true
        let m = TickerMotion(s, box: 1000, text: 400, speed: 100)
        #expect(m.offset(at: 0) == 1000 && m.offset(at: 5) == 500 && m.period == 500 && m.copies == 3)
        #expect(near(m.offset(at: 10 + 2.5), -250, 1e-6) && near(m.offset(at: 10 + 5), 0, 1e-6), "starts over without a gap")
        s.repeats = false; let once = TickerMotion(s, box: 1000, text: 400, speed: 100); #expect(once.offset(at: 14) == -400 && once.offset(at: 99) == -400)
    }
    @Test func tickerMovesAndStaysInItsBox() throws {
        var e = textBox("T", words(String(repeating: "moving words ", count: 12), "Helvetica-Bold", 90), ProRect(400, 400, 1000, 200)); var s = ProScroller(); s.isEnabled = true; s.startsOffScreen = true; e.scroller = s
        let b = try Bench(); b.put(makeSlide([e]))
        #expect(try b.pixels(after: 0).ink(ProRect(400, 400, 1000, 200)) < 0.01, "starts off the box")
        let later = try b.pixels(after: 3); #expect(later.ink(ProRect(1100, 400, 300, 200)) > 0.05); #expect(later.ink(ProRect(0, 0, 390, 1080)) == 0 && later.ink(ProRect(1420, 0, 490, 1080)) == 0)
    }

    // MARK: Timers and links
    @Test func aTimerChangesWithoutATransition() async throws {
        let c = temporaryContext(), t = TimerSpec(name: "T", kind: .countdown(seconds: 60)); c.workspace.timers.items = [t]; c.live.timerText[t.id] = "1:00"
        var e = textBox("T", words("0:00", "Helvetica-Bold", 300), ProRect(0, 300, 1920, 400)); e.textLink = link(3) { $0.set(2, string: "T") }
        let b = try Bench(c); b.put(makeSlide([e, colorBox(ProRect(0, 0, 1920, 200), red)]), .init(.dissolve, duration: 2)); _ = try b.pixels(after: 2.5)
        let stack = try #require(b.picture.root.sublayers?.first { ($0.sublayers?.count ?? 0) > 0 }), node = stack.sublayers![0], first = try b.pixels(after: 3)
        c.live.timerText[t.id] = "0:59"; b.picture.refresh(animated: true)
        #expect(stack.sublayers?.count == 1 && stack.sublayers![0] === node, "the same slide, not a new one")
        let now = try b.pixels(after: 3); #expect(now.at(960, 100).r > 0.95, "nothing else flickers"); #expect(now.ink(ProRect(0, 300, 1920, 400)) > 0.02 && now.ink(ProRect(0, 300, 1920, 400)) != first.ink(ProRect(0, 300, 1920, 400)))
        c.live.timerColor[t.id] = red; b.picture.refresh(animated: true)
        #expect(try b.pixels(after: 3).ink(ProRect(0, 300, 1920, 400)) > 0.02)
    }
    @Test func linkedTextValues() throws {
        let c = temporaryContext(), url = try Sample.song(in: c.workspace), doc = try c.documents.document(url); c.commands.show(cue: doc.sequence()[1].cue.id, in: doc)
        c.live.stageMessage = "Two minutes"; c.live.videoRemaining = 65; c.live.audioRemaining = 3601; c.live.timecode = "01:00:00:00"; c.live.isRecording = true
        let v = LiveValues(c), cases: [(Int, (inout WireMessage) -> Void, String)] = [
            (10, { _ in }, "Every colour finds its name\nКаждый цвет находит имя"), (10, { $0.set(1, int: 1) }, "Hold the note and let it go\nДержи ноту и отпусти"), (10, { $0.set(2, int: 2); $0.set(4, string: "Second") }, "Каждый цвет находит имя"),
            (11, { _ in }, "Two minutes"), (12, { _ in }, "1:05"), (23, { _ in }, "1:00:01"), (15, { _ in }, "Verse 1"), (22, { _ in }, "2"), (22, { $0.set(1, int: 1) }, "2"), (22, { $0.set(1, int: 2) }, "4"), (24, { _ in }, "Morning light"), (33, { _ in }, "01:00:00:00"), (20, { _ in }, "Recording")]
        for (n, f, want) in cases { #expect(v.string(link(n, f)) == want, "link \(n)") }
        #expect(v.string(link(4))?.isEmpty == false)
    }
    @Test func conditionsShowAndHide() throws {
        let c = temporaryContext(); var e = colorBox(ProRect(0, 0, 1920, 1080), red)
        func with(_ m: ProVisibility.Mode, _ x: [ProVisibility.Condition]) -> ProElement { var v = ProVisibility(); v.mode = m; v.conditions = x; e.visibility = v; return e }
        let v = LiveValues(c)
        #expect(!v.isVisible(with(.all, [.video(.hasTimeLeft)]))); c.live.videoRemaining = 10; #expect(v.isVisible(with(.all, [.video(.hasTimeLeft)])))
        #expect(!v.isVisible(with(.all, [.video(.hasTimeLeft), .recording(true)]))); #expect(v.isVisible(with(.any, [.video(.hasTimeLeft), .recording(true)]))); #expect(!v.isVisible(with(.none, [.video(.hasTimeLeft)])))
        #expect(v.isVisible(with(.all, [.other(Data())])), "a condition nobody can judge does not hide anything")
        let b = try Bench(c); c.live.videoRemaining = nil; b.put(makeSlide([with(.all, [.recording(true)])])); #expect(try b.pixels().at(960, 540).r < 0.05)
        c.live.isRecording = true; b.picture.refresh(animated: true); #expect(try b.pixels(after: 1).at(960, 540).r > 0.9)
    }

    // MARK: Stage
    @Test func everyStageValue() throws {
        let c = temporaryContext(), ws = c.workspace, url = try Sample.song(in: ws), doc = try c.documents.document(url); c.commands.show(cue: doc.sequence()[0].cue.id, in: doc)
        let t = TimerSpec(name: "T", kind: .countdown(seconds: 60)); ws.timers.items = [t]; c.live.timerText[t.id] = "0:09"; c.live.timerColor[t.id] = red; c.live.videoRemaining = 5; c.live.audioRemaining = 70; c.live.stageMessage = "Hi"; c.live.timecode = "00:00:01:00"
        c.live.slide!.slide.notesRTF = words("Bring the choir"); c.live.slide!.next!.notesRTF = words("Sit down")
        let v = StageValues(c), main = ws.screens.items[0].id
        let want: [(StageLayoutSpec.Content, String)] = [(.text("Fixed"), "Fixed"), (.currentSlideText, "Morning light on quiet water\nУтренний свет на тихой воде"), (.nextSlideText, "Every colour finds its name\nКаждый цвет находит имя"), (.currentNotes, "Bring the choir"), (.nextNotes, "Sit down"), (.timer(t.id), "0:09"), (.videoCountdown, "0:05"), (.audioCountdown, "1:10"), (.stageMessage, "Hi"), (.groupName, "Verse 1"), (.slideCount, "1 / 4"), (.presentationName, "Morning light"), (.timecode, "00:00:01:00"), (.captureStatus, "Not recording")]
        for (k, s) in want { guard case .text(let got, _) = v.value(k) else { Issue.record("\(k)"); continue }; #expect(got == s, "\(k)") }
        #expect(v.value(.timer(t.id)) == .text("0:09", red)); #expect(v.value(.screenPreview(main)) == .screen(main)); #expect(v.value(.screenPreview(ws.screens.items[1].id)) == .nothing, "a stage inside a stage would never end")
        if case .slide(let s) = v.value(.currentSlideImage) { #expect(s == c.live.slide!.slide) } else { Issue.record("no picture") }; if case .slide(let s) = v.value(.nextSlideImage) { #expect(s == c.live.slide!.next!) } else { Issue.record("no next picture") }
        if case .text(let s, _) = v.value(.clock) { #expect(!s.isEmpty) }
        #expect(v.value(.chordChart) == .nothing)
        let chart = ws.mediaURL.appendingPathComponent("chart.png"); try NSBitmapImageRep(cgImage: TestPattern.white.image(ProSize(40, 40), name: "")!).representation(using: .png, properties: [:])!.write(to: chart)
        c.live.slide!.slide.raw.edit([4]) { $0.set(1, string: chart.absoluteString) }; #expect(v.value(.chordChart) == .file(chart))
        c.live.slide = nil; #expect(v.value(.currentSlideText) == .text("", nil) && v.value(.slideCount) == .text("", nil))
    }
    @Test func startingLayoutsFitTheScreen() {
        #expect(StageLayoutSpec.startingLayouts.count == 3)
        for l in StageLayoutSpec.startingLayouts { for (i, b) in l.boxes.enumerated() {
            let f = CGRect(b.frame); #expect(CGRect(x: 0, y: 0, width: 1920, height: 1080).contains(f)); #expect(!l.boxes[(i + 1)...].contains { CGRect($0.frame).intersects(f) }, "\(l.name) box \(i)")
            #expect(NSFont(name: b.font, size: 10) != nil)
        } }
    }
    @Test func stageShowsTheMessageEvenWithoutABox() throws {
        let c = temporaryContext(); var l = StageLayoutSpec(name: "A"); l.boxes = [.init(.text("Now"), frame: ProRect(0, 0, 1920, 400))]; c.workspace.stageLayouts.items = [l]
        let b = try Bench(c, stage: true); b.picture.refresh(animated: false); #expect(try b.pixels().ink(ProRect(0, 0, 1920, 400)) > 0.005); #expect(try b.pixels().ink(ProRect(0, 860, 1920, 200)) == 0)
        c.live.stageMessage = "Two minutes left"; b.picture.refresh(animated: false); #expect(try b.pixels().ink(ProRect(0, 920, 1920, 150)) > 0.5)
    }
    @Test func timerColoursAndFlashesAreDrawnAtOnce() throws {
        let c = temporaryContext(), t = TimerSpec(name: "T", kind: .countdown(seconds: 60)); c.workspace.timers.items = [t]; c.live.timerText[t.id] = "88:88"
        /// Lit pixels in the upper part, and how many of them are red.
        func lit(_ p: Pixels) -> (all: Int, red: Int) { var n = (all: 0, red: 0); for y in stride(from: 5.0, to: 500, by: 10) { for x in stride(from: 5.0, to: 1920, by: 10) { let k = p.at(x, y); if k.r > 0.6 { n.all += 1; if k.g < 0.2 { n.red += 1 } } } }; return n }
        var l = StageLayoutSpec(name: "A"); l.boxes = [.init(.timer(t.id), frame: ProRect(0, 0, 1920, 500)), .init(.stageMessage, frame: ProRect(0, 600, 1920, 400))]; for i in l.boxes.indices { l.boxes[i].size = 300 }; c.workspace.stageLayouts.items = [l]
        var e = textBox("T", words("0:00", "Helvetica-Bold", 300), ProRect(0, 0, 1920, 500)); e.textLink = link(3) { $0.set(2, string: "T") }
        for stage in [true, false] {
            let b = try Bench(c, stage: stage); if stage { b.picture.refresh(animated: true) } else { b.put(makeSlide([e]), .init(.dissolve, duration: 2)); _ = try b.pixels(after: 2.5) }
            c.live.timerColor[t.id] = nil; b.picture.refresh(animated: true); let own = lit(try b.pixels(after: stage ? 0 : 3)); #expect(own.all > 100 && own.red == 0, "its own colour, stage \(stage)")
            c.live.timerColor[t.id] = red; b.picture.refresh(animated: true); let asked = lit(try b.pixels(after: stage ? 0 : 3)); #expect(asked.all > 100 && asked.red > asked.all * 9 / 10, "the colour asked for, stage \(stage)")
        }
        let b = try Bench(c, stage: true); b.picture.refresh(animated: true)
        for (text, shown) in [("Now", true), ("", false), ("Now", true)] { c.live.stageMessage = text; b.picture.refresh(animated: true); #expect((try b.pixels().ink(ProRect(0, 600, 1920, 400)) > 0.02) == shown, "no transition in between") }
    }
    @Test func assigningALayout() throws {
        let c = temporaryContext(); c.workspace.stageLayouts.items = StageLayoutSpec.startingLayouts; let s = c.workspace.screens.items[1].id, l = c.workspace.stageLayouts.items[2]
        #expect(StageCompositor.layout(for: s, in: c.workspace).name == "Now and next"); c.commands.run(.stageLayout(screen: s, layout: l.id)); #expect(StageCompositor.layout(for: s, in: c.workspace) == l)
    }

    // MARK: Screens and the module
    @Test func aCopiedScreenHasNoOutputAndTheSameLook() throws {
        let m = try Sample.model(), ws = m.context.workspace, first = ws.screens.items[0]; let id = try #require(m.duplicateScreen(first.id)), copy = try #require(ws.screens[id: id])
        #expect(copy.name == "Main wall copy" && copy.outputs[0].kind == .none && ws.looks.items[0].screen(id).theme != nil && ws.screens.items[1].id == id)
        m.deleteScreen(id); #expect(ws.screens[id: id] == nil && ws.looks.items.allSatisfy { $0.screens[id] == nil })
    }
    @Test func startingLayoutsAreOfferedOnce() {
        let c = temporaryContext(), m = ScreensModel(c); #expect(c.workspace.stageLayouts.items.count == 3)
        c.workspace.stageLayouts.items = []; m.preferences.save(); let again = AppContext(workspace: Workspace(root: c.workspace.root)); c.workspace.stageLayouts.save(); _ = ScreensModel(again); #expect(again.workspace.stageLayouts.items.isEmpty)
    }
    @Test func menusHaveTheirOwnShortcuts() {
        let c = temporaryContext(), m = ScreensModule(); m.activate(c); let used = c.ui.menuItems.filter { !$0.key.isEmpty }.map { "\($0.modifiers.rawValue)\($0.key)" }
        #expect(Set(used).count == used.count && c.ui.menuItems.contains { $0.title == "Turn all outputs off" }); #expect(c.ui.entries(.window).map(\.id) == ["screens"])
    }
}

/// 1080p at 60 frames leaves 16.7 ms per frame. Measured with real sizes; the limits are loose because other work may run on this Mac.
@Suite(.serialized) @MainActor struct Speed {
    @Test func changingSlidesNeverHoldsUpTheMainThread() async throws {
        let c = temporaryContext(), url = try Sample.song(in: c.workspace), ref = try Sample.theme(in: c.workspace), doc = try c.documents.document(url), id = c.workspace.screens.items[0].id
        var l = c.look; l.screens[id] = { var s = LookSpec.Screen(); s.theme = ref; return s }(); c.live.lookID = l.id; c.live.editedLook = l; c.live.slideTransition = .init(.dissolve, duration: 0.1)
        let p = OutputCompositor(context: c, screenID: id); p.resize(to: CGSize(width: 1920, height: 1080), scale: 1); p.refresh(animated: false)
        c.commands.show(cue: doc.sequence()[0].cue.id, in: doc); try await Task.sleep(for: .milliseconds(400))
        RenderStatistics.shared.reset()
        var command: [Double] = []
        for i in 0..<16 { let t = CACurrentMediaTime(); c.commands.show(cue: doc.sequence()[i % 4].cue.id, in: doc, position: i % 4); command.append((CACurrentMediaTime() - t) * 1000); try await Task.sleep(for: .milliseconds(60)) }
        let s = RenderStatistics.shared.summary, sorted = command.sorted()
        print("SPEED 1080p: drawing \(s.lastDraw) ms last, \(s.slowestDraw) ms slowest over \(s.count); main thread \(s.slowestMain) ms slowest; command \(sorted[8]) ms median")
        #expect(s.slowestMain < 16.7 && sorted[8] < 8)
    }
    @Test func aFrameOfATransitionIsCheap() throws {
        let size = CGSize(width: 1920, height: 1080), c = temporaryContext(), id = c.workspace.screens.items[0].id, p = OutputCompositor(context: c, screenID: id); p.resize(to: size, scale: 1)
        c.live.slideTransition = .init(.dissolve, duration: 5); c.live.slide = LiveSlide(document: nil, cueID: "a", slide: makeSlide([textBox("", words("One"))], background: red)); p.refresh(animated: false)
        let f = try #require(FrameRenderer(p.root, size: size)); c.live.slide = LiveSlide(document: nil, cueID: "b", slide: makeSlide([textBox("", words("Two"))], background: blue)); p.refresh(animated: true)
        _ = f.image(at: CACurrentMediaTime()); let start = CACurrentMediaTime(); for i in 0..<120 { f.render(at: start + Double(i) / 60) }
        let each = (CACurrentMediaTime() - start) / 120 * 1000; print("SPEED 1080p dissolve: \(each) ms per frame"); #expect(each < 16.7)
    }
}
