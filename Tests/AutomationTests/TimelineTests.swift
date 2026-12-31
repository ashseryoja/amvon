import CoreMIDI
import SwiftUI
import Foundation
import Testing
import Core
import ProFormat
@testable import Automation

@MainActor final class Stage {
    let context = temporaryContext(), document: PresentationDocument, recorder: ActionRecorder, player: TimelinePlayer
    var date = Date(timeIntervalSince1970: 1_800_000_000), ran: [Command] = []
    init() throws {
        document = try sample(context); recorder = ActionRecorder(context); player = TimelinePlayer(context, recorder: recorder)
        player.usesTimer = false; player.now = { [unowned self] in self.date }
        context.commands.performed.sink { [unowned self] in self.ran.append($0) }.store(in: &bag)
        player.open(document.url)
    }
    private var bag: Set<AnyCancellable> = []
    func pass(_ s: Double, step: Double = 0.02) { var left = s; while left > 1e-9 { let d = min(step, left); date += d; left -= d; player.tick() } }
    func slide(_ i: Int) -> Command { .slide(presentation: document.url.path, cue: document.content.sequence()[i].cue.id) }
    func fill(_ cues: [(Double, Command)]) { player.edit("Fill") { $0.cues = cues.map { TimelineCue(time: $0.0, command: $0.1) } } }
}
import Combine

@MainActor @Suite struct Timelines {
    @Test func runsCuesOnceAndInOrder() throws {
        let s = try Stage(); s.fill([(2, sign("b")), (0, sign("a")), (2.01, sign("c"))])
        s.player.play(); s.pass(1); #expect(s.ran == [sign("a")]); s.pass(0.99); #expect(s.ran.count == 1); s.pass(0.5); #expect(s.ran == ["a", "b", "c"].map { sign($0) })
        s.pass(5); #expect(s.ran.count == 3); #expect(!s.player.isPlaying); #expect(abs(s.player.position - 4.01) < 0.001)
        s.player.play(); s.pass(0.1); #expect(s.ran.count == 4) // from the beginning again
    }
    @Test func pausesSeeksAndLoops() throws {
        let s = try Stage(); s.fill([(1, sign("a")), (3, sign("b"))]); s.player.edit("Length") { $0.length = 4 }
        s.player.play(); s.pass(0.5); s.player.pause(); s.date += 100; s.player.tick(); #expect(s.ran.isEmpty); #expect(abs(s.player.position - 0.5) < 0.001)
        s.player.play(); s.player.seek(2); #expect(s.ran.isEmpty); s.pass(1.5); #expect(s.ran == [sign("b")])
        s.player.edit("Loop") { $0.loops = true }; s.pass(4); #expect(s.player.isPlaying); #expect(s.ran == ["b", "a", "b"].map { sign($0) })
    }
    @Test func startingInTheMiddleShowsTheSlideThatBelongsThere() throws {
        let s = try Stage(); s.fill([(0, s.slide(0)), (5, s.slide(1)), (10, s.slide(2)), (10, sign("x"))])
        s.player.seek(7); #expect(s.context.live.slide == nil); s.player.play(); #expect(s.context.live.slide?.index == 1); #expect(s.context.live.props.isEmpty); s.pass(3.1); #expect(s.context.live.slide?.index == 2); #expect(s.context.live.props.contains(signID("x")))
    }
    @Test func recordsWhatTheUserDidAndNothingElse() async throws {
        let s = try Stage(), c = s.context; var m = MacroSpec(name: "M"); m.commands = [sign("inner"), .clear(.media)]; c.workspace.macros.items = [m]
        s.player.isRecording = true; s.player.play(); s.pass(1); c.commands.run(.nextSlide); s.recorder.flush(); s.pass(1); c.commands.run(.macro(id: m.id, name: "M")); s.recorder.flush()
        s.pass(1); c.commands.show(cue: s.document.content.sequence()[2].cue.id, in: s.document, position: 2); #expect(await until { s.player.timeline?.cues.count == 3 })
        let cues = try #require(s.player.timeline?.cues); #expect(cues.map(\.command) == [s.slide(0), .macro(id: m.id, name: "M"), s.slide(2)]); #expect(cues.map(\.position) == [0, nil, 2]); for (a, b) in zip(cues.map(\.time), [1.0, 2, 3]) { #expect(abs(a - b) < 0.03) }
        s.player.isRecording = false; s.player.seek(0); s.pass(3.5); s.recorder.flush(); #expect(s.player.timeline?.cues.count == 3) // playing back records nothing
        s.player.undo.undoLists(); #expect(s.player.timeline?.cues.count == 2); s.player.undo.lists.redo(); #expect(s.player.timeline?.cues.count == 3)
    }
    @Test func separatesASlideFromItsOwnActions() throws {
        let u = URL(fileURLWithPath: "/a.pro"), item = MediaItem(name: "V", path: "/v.mov", kind: .video)
        var cue = ProCue.blank(size: ProSize(1920, 1080)), action = ProAction(kind: .media), macro = ProAction(kind: .macro); action.media = ProMedia(url: URL(fileURLWithPath: item.path), content: .video); macro.macro = ("ID", "Lights"); cue.actions += [action, macro]
        let shown = ActionRecorder.Event.shown(document: u, cue: cue, position: 4), slide = ActionRecorder.Action(command: .slide(presentation: "/a.pro", cue: cue.id), position: 4)
        func roots(_ e: [ActionRecorder.Event]) -> [ActionRecorder.Action] { ActionRecorder.actions(e, macro: { id, _ in id == "ID" ? [.look(UUID(uuidString: "00000000-0000-0000-0000-000000000001")!)] : id == "Outer" ? [.nextSlide, .clearAll] : [] }, own: { _ in [.media(MediaItem(name: "V", path: "/v.mov", kind: .video)), .macro(id: "id", name: "")] }) }
        let own: [ActionRecorder.Event] = [.ran(.macro(id: "ID", name: "Lights")), .ran(.look(UUID(uuidString: "00000000-0000-0000-0000-000000000001")!)), .ran(.media(item)), shown]
        #expect(roots(own) == [slide]); #expect(roots([.ran(.nextSlide)] + own) == [slide]); #expect(roots([.ran(.media(item))]) == [.init(command: .media(item))]); #expect(roots([.ran(.nextSlide)]) == [])
        #expect(roots([.ran(.macro(id: "Outer", name: ""))] + [.ran(.nextSlide)] + own + [.ran(.clearAll), .ran(sign("x"))]) == [.init(command: .macro(id: "Outer", name: "")), .init(command: sign("x"))])
    }
    /// Through the real command centre, with a slide that also clears a layer and starts a timer.
    @Test func recordsOnlyTheSlideNotWhatItStarts() async throws {
        let s = try Stage(), c = s.context, timer = TimerSpec(name: "Talk", kind: .countdown(seconds: 60)); c.workspace.timers.items = [timer]
        s.document.edit("Actions") { p in let i = p.cues.firstIndex { $0.id == p.sequence()[1].cue.id }!; for k in [Command.timer(timer.id, .start), .clear(.props)] { p.cues[i].actions.append(ProAction(k, in: c)!) } }
        s.player.isRecording = true; c.commands.run(s.slide(1)); #expect(s.ran.contains(.timer(timer.id, .start)) && s.ran.contains(.clear(.props)))
        #expect(await until { !(s.player.timeline?.cues.isEmpty ?? true) }); c.commands.run(.timer(timer.id, .stop)); #expect(await until { s.player.timeline?.cues.count == 2 })
        #expect(Set(s.player.timeline!.cues.map(\.command)) == [s.slide(1), .timer(timer.id, .stop)])
    }
    @Test func soundLeadsTheTime() throws {
        let s = try Stage(), deck = Deck(); s.context.playback = deck; let song = MediaItem(name: "Song", path: "/song.mp3", kind: .audio)
        s.player.edit("Sound") { $0.audio = song; $0.audioLength = 60; $0.cues = [TimelineCue(time: 10, command: sign("x"))] }
        s.context.commands.register { if case .audio(var m) = $0 { m.inPoint = 0; s.context.live.audio = LiveMedia(m); return true }; return false } // the bin has its own settings for this file
        s.player.seek(9); s.player.play(); #expect(s.context.live.audio?.item.inPoint == 9); #expect(s.context.live.audio?.item.playback == .stop)
        deck.status?.position = 9.4; s.pass(0.02); #expect(abs(s.player.position - 9.4) < 0.001); deck.status?.position = 10.1; s.pass(0.7, step: 0.7); #expect(s.context.live.props.contains(signID("x")))
        s.player.pause(); #expect(s.context.live.audio == nil)
    }
    @Test func answersCommandsAndClearing() throws {
        let s = try Stage(), c = s.context; c.commands.register { if case .timeline(let p, let on) = $0 { return s.player.handle(URL(fileURLWithPath: p), play: on) }; return false }
        #expect(!c.commands.run(.timeline(presentation: s.document.url.path, play: true))); s.fill([(0, .clearAll), (9, .nextSlide)])
        #expect(c.commands.run(.timeline(presentation: s.document.url.path, play: true))); s.pass(1); #expect(s.player.isPlaying) // its own Clear does not stop it
        #expect(c.commands.run(.timeline(presentation: s.document.url.path, play: false))); #expect(!s.player.isPlaying); s.player.play(); c.commands.run(.clearAll); #expect(!s.player.isPlaying)
        var g = ClearGroupSpec(name: "Text", layers: [.slide]); g.stopsTimelines = false; c.workspace.clearGroups.items = [g]; s.player.play(); c.commands.run(.clearGroup(g.id)); #expect(s.player.isPlaying); c.workspace.clearGroups.items[0].stopsTimelines = true; c.commands.run(.clearGroup(g.id)); #expect(!s.player.isPlaying)
    }
    @Test func staysWithARenamedPresentation() throws {
        let s = try Stage(), c = s.context; let before = try Data(contentsOf: s.document.url); s.fill([(0, s.slide(1))]); s.player.library.store.save(); #expect(try Data(contentsOf: s.document.url) == before)
        let new = s.document.url.deletingLastPathComponent().appendingPathComponent("Renamed.pro"); try FileManager.default.moveItem(at: s.document.url, to: new)
        let p = TimelinePlayer(c, recorder: ActionRecorder(c)); p.usesTimer = false; p.open(new); #expect(p.timeline?.cues.count == 1); p.play(); p.now = { Date().addingTimeInterval(1) }; p.tick(); #expect(c.live.slide?.document?.lastPathComponent == "Renamed.pro"); #expect(c.live.slide?.index == 1)
    }
    @Test func followsTimecode() throws {
        let s = try Stage(); s.fill([(1, sign("a")), (5, sign("b"))]); s.player.edit("Follow") { $0.followsTimecode = true; $0.timecodeStart = 3600 }
        s.player.follow(100); #expect(!s.player.isPlaying)
        var t = 3600.0; func run(_ n: Double) { for _ in 0..<Int(n * 25) { t += 0.04; s.date += 0.04; s.player.follow(t); s.player.tick() } }
        run(2); #expect(s.player.isFollowing); #expect(abs(s.player.position - 2) < 0.06); #expect(s.ran == [sign("a")])
        t = 3604.5; run(1); #expect(s.ran == [sign("a"), sign("b")]); s.player.follow(nil); #expect(!s.player.isPlaying)
        s.player.open(try sample(s.context, name: "Other").url); s.player.follow(3601); #expect(s.player.timeline?.cues.count == 2); #expect(s.player.isFollowing) // finds the timeline this time belongs to
    }
    @Test func goesPastTheEndToAddSomethingThere() throws {
        let s = try Stage(); #expect(s.player.timeline?.reach == 10); s.player.seek(8); #expect(s.player.position == 8); s.player.add(sign("a"), at: s.player.position); #expect(s.player.timeline?.end == 10); s.player.seek(500); #expect(s.player.position == s.player.timeline?.reach && s.player.position > 12)
        s.player.play(); #expect(s.player.position == 0, "from the beginning"); s.player.seek(500); #expect(s.player.position == 10, "while it plays, no further than the end"); s.pass(0.1); #expect(!s.player.isPlaying)
        s.player.isRecording = true; s.player.play(); s.pass(30, step: 0.5); #expect(s.player.position > 25 && s.player.span > s.player.position); s.player.pause(); s.player.isRecording = false; s.player.seek(0); #expect(s.player.span == s.player.timeline?.reach)
    }
    @Test func takesOverWhatABackupHolds() throws {
        let s = try Stage(); s.fill([(1, sign("a")), (2, sign("b"))]); let kept = try JSONEncoder().encode(s.player.library.store.items); s.player.delete(Set(s.player.timeline!.cues.map(\.id))); s.player.play(); #expect(s.player.timeline?.cues.isEmpty == true)
        try s.player.library.store.replace(with: kept); #expect(s.player.timeline?.cues.count == 2 && !s.player.isPlaying && !s.player.undo.lists.canUndo); s.player.edit("Loop") { $0.loops = true }; #expect(s.player.library.store.items.count == 1 && s.player.library.store.items[0].cues.count == 2, "nothing of the old one is written back")
        try s.player.library.store.replace(with: Data("[]".utf8)); #expect(s.player.timeline?.cues.isEmpty == true && s.player.timeline?.path == "Libraries/" + s.document.url.pathComponents.suffix(2).joined(separator: "/"))
    }
    @Test func numbersFollowTheOrderInUse() throws {
        let s = try Stage(), c = s.context, first = s.document.content.sequence()[0].cue.id; s.document.edit("Order") { p in
            var refrain = ProGroup(name: "Refrain", color: ProColor(1, 0, 0)); refrain.cueIDs = [p.groups[0].cueIDs.removeLast()]
            p.groups.append(refrain); p.arrangements = [ProArrangement(name: "Refrain first", groupIDs: [refrain.id, p.groups[0].id])]
        }
        let slide = Command.slide(presentation: s.document.url.path, cue: first); #expect(slide.title(in: c) == "Show “Sample”, slide 1"); s.document.arrangement = s.document.content.arrangements[0].id
        #expect(slide.title(in: c) == "Show “Sample”, slide 2"); let api = RemoteActions(c, catalog: Catalog(c)); try api.run(["action": "slideNumber", "number": 2]); #expect(c.live.slide?.cueID == first && c.live.slide?.index == 1)
    }
    @Test func readsTypedPositions() { #expect(TimeText.read("1:15.5") == 75.5); #expect(TimeText.read("90") == 90); #expect(TimeText.read("1:00:00") == 3600); for b in ["", "x", "-1", "1::2", "nan"] { #expect(TimeText.read(b) == nil) }; #expect(TimeText.write(75.5) == "1:15.50") }
}

@MainActor @Suite struct Devices {
    @Test func runsMappingsLearnsAndIgnoresHeldPedals() {
        let m = MIDIService(); var ran: [Command] = []; m.run = { ran.append($0) }
        var s = MIDISettings(); s.mappings = [MIDIMapping(channel: 1, kind: .note, number: 60, command: .nextSlide), MIDIMapping(channel: nil, kind: .control, number: 64, command: .clearAll)]; m.settings = s
        func play(_ b: [UInt8]) { m.handle(MIDIMessage(b)!, from: "Keys") }
        play([0x90, 60, 9]); play([0x90, 60, 0]); play([0x80, 60, 0]); play([0x91, 60, 9]); #expect(ran == [.nextSlide])
        for v in [10, 63, 64, 90, 127, 70, 20, 80] as [UInt8] { play([0xb3, 64, v]) }; #expect(ran == [.nextSlide, .clearAll, .clearAll])
        var got: MIDIMessage?; m.learn = { x, _ in got = x }; play([0x80, 60, 0]); #expect(got == nil); play([0x90, 60, 9]); #expect(got?.number == 60); #expect(ran.count == 3); play([0x90, 60, 9]); #expect(ran.count == 4)
    }
    /// Through CoreMIDI itself, over ports made for the test.
    @Test func sendsAndReceivesThroughTheSystem() async throws {
        let name = "Amvon test \(UUID().uuidString.prefix(6))", a = MIDIService(virtualName: name + " A"), b = MIDIService(virtualName: name + " B"); var got: [MIDIMessage] = []
        b.received = { got.append($0) }; var s = MIDISettings(); s.isOn = true; b.settings = s; try #require(b.error == nil); s.outputs = [name + " B"]; a.settings = s; defer { a.settings = MIDISettings(); b.settings = MIDISettings() }
        #expect(await until { a.outputs.contains { $0.name == name + " B" } }); #expect(!a.outputs.contains { $0.name == name + " A" })
        #expect(a.send([0x92, 61, 99, 0xf0, 0x7f, 1, 2, 3, 4, 5, 6, 7, 0xf7])); #expect(!a.send([1, 2])); #expect(await until { Set(got.map(\.bytes)).count == 2 })
        #expect(Set(got.map(\.bytes)) == [[0x92, 61, 99], [0xf0, 0x7f, 1, 2, 3, 4, 5, 6, 7, 0xf7]])
        b.settings = MIDISettings(); #expect(await until { !a.outputs.contains { $0.name == name + " B" } }) // unplugged
    }
    func send(_ d: Data, to port: UInt16) { let fd = socket(AF_INET, SOCK_DGRAM, 0); defer { close(fd) }; var a = sockaddr_in(); a.sin_family = sa_family_t(AF_INET); a.sin_port = port.bigEndian; inet_pton(AF_INET, "127.0.0.1", &a.sin_addr); _ = d.withUnsafeBytes { p in withUnsafePointer(to: &a) { $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { sendto(fd, p.baseAddress, p.count, 0, $0, socklen_t(MemoryLayout<sockaddr_in>.size)) } } } }
    @Test func hearsOnlyAllowedSenders() async throws {
        let o = OSCService(), lo = [NetworkInterface(name: "lo0", title: "", address: "127.0.0.1")]; var got: [OSCMessage] = []; o.receive = { got.append($0) }; defer { o.stop() }
        var s = OSCSettings(); s.port = 0; o.apply(s, interfaces: lo); #expect(o.state == .off); s.isOn = true; o.apply(s, interfaces: lo); guard case .on(_, let port) = o.state else { Issue.record("not listening: \(o.state)"); return }
        send(Data("junk".utf8), to: port); send(OSCMessage(address: "/amvon/next").encoded(), to: port); #expect(await until { got.count == 1 }); #expect(o.last?.accepted == true)
        s.allowed = ["10.0.0.1"]; o.apply(s, interfaces: lo); guard case .on(_, let second) = o.state else { return }; send(OSCMessage(address: "/amvon/next").encoded(), to: second); #expect(await until { o.last?.accepted == false }); #expect(got.count == 1)
        s.interface = "en99"; o.apply(s, interfaces: lo); if case .failed = o.state {} else { Issue.record("should not listen") }
    }
}

@MainActor @Suite struct WholeModule {
    @Test func startsQuietAndKeepsSettings() async throws {
        let c = temporaryContext(), m = AutomationModel(c); #expect(m.serverState == .stopped); #expect(m.osc.state == .off); #expect(!m.settings.midi.isOn); #expect(m.settings.access.control == nil)
        m.settings.network.interface = "lo0"; m.settings.network.port = 0; m.settings.network.isOn = true
        #expect(await until { if case .running = m.serverState { return true }; return false }); let code = try #require(m.codes[.control]); #expect(code.count == 9); #expect(await until { m.settings.access.control != nil })
        #expect(m.addresses.allSatisfy { $0.hasPrefix("http://127.0.0.1:") }); m.settings.network.isOn = false; #expect(await until { m.serverState == .stopped })
        #expect(await until { FileManager.default.fileExists(atPath: c.workspace.root.appendingPathComponent("Settings/automation.json").path) }); let file = try String(contentsOf: c.workspace.root.appendingPathComponent("Settings/automation.json"), encoding: .utf8); #expect(!file.contains(code))
        let again = AutomationModel(AppContext(workspace: Workspace(root: c.workspace.root))); #expect(again.settings.network.interface == "lo0"); #expect(again.codes.isEmpty); #expect(again.auth.isReady)
    }
    /// The list of actions works without a mouse: type, arrows, Return.
    @Test func picksAnActionWithTheKeyboard() async throws {
        let c = temporaryContext(); c.workspace.timers.items = [TimerSpec(name: "Talk", kind: .countdown(seconds: 60))]; var picked: Command?
        let w = NSWindow(contentRect: CGRect(x: 0, y: 0, width: 580, height: 400), styleMask: [.titled], backing: .buffered, defer: false); w.isReleasedWhenClosed = false; w.contentView = NSHostingView(rootView: CommandPicker(context: c) { picked = $0 })
        func press(_ s: String, _ code: UInt16) { w.sendEvent(NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: [], timestamp: 0, windowNumber: w.windowNumber, context: nil, characters: s, charactersIgnoringModifiers: s, isARepeat: false, keyCode: code)!) }
        #expect(await until { w.firstResponder is NSTextView }); press(String(UnicodeScalar(NSDownArrowFunctionKey)!), 125); try await Task.sleep(for: .milliseconds(80)); press("\r", 36); #expect(await until { picked == .previousSlide })
        for (s, k) in [("t", 17), ("a", 0), ("l", 37), ("k", 40)] as [(String, UInt16)] { press(s, k) }; try await Task.sleep(for: .milliseconds(80)); press("\r", 36); #expect(await until { picked == .timer(c.workspace.timers.items[0].id, .start) }); w.close()
    }
    @Test func namesEveryCommandInPlainWords() throws {
        let c = temporaryContext(), d = try sample(c), timer = TimerSpec(name: "Break", kind: .countdown(seconds: 5)); c.workspace.timers.items = [timer]
        let all: [Command] = [.clear(.videoInput), .clearAll, .clearGroup(UUID()), .look(c.workspace.looks.items[0].id), .stageLayout(screen: UUID(), layout: UUID()), .macro(id: "x", name: ""), .timer(timer.id, .start), .showTimer(timer.id, on: true), .adjustTimer(timer.id, by: -30), .prop(UUID(), on: true), .media(MediaItem(name: "A", path: "/a", kind: .image)), .audio(MediaItem(name: "A", path: "/a", kind: .audio)), .videoInput(UUID()), .slide(presentation: d.url.path, cue: d.content.sequence()[1].cue.id), .nextSlide, .previousSlide, .timeline(presentation: d.url.path, play: true), .record(true), .midi([0x90, 60, 100])]
        for x in all { let s = x.title(in: c); #expect(!s.isEmpty); #expect(!s.contains("(") || s.contains("C4 (60)"), "\(s)"); #expect(s.range(of: "[0-9A-F]{8}-", options: .regularExpression) == nil, "\(s)"); #expect(s.first?.isUppercase == true) }
        #expect(Command.timer(timer.id, .start).title(in: c) == "Start timer “Break”"); #expect(all[13].title(in: c) == "Show “Sample”, slide 2"); #expect(CommandList(c).sections().allSatisfy { !$0.commands.isEmpty })
    }
}
