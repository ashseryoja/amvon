import AppKit
import Carbon.HIToolbox
import Testing
import ProFormat
@testable import Core
@testable import Render
@testable import LiveTools

@MainActor @Suite struct Macros {
    @discardableResult func macro(_ b: Bench, _ name: String, _ commands: [Command]) -> MacroSpec { var m = MacroSpec(name: name); m.commands = commands; b.ws.macros.items.append(m); return m }
    func call(_ m: MacroSpec) -> Command { .macro(id: m.id, name: m.name) }

    @Test func runsInOrder() {
        let b = Bench(), t = b.add(.countdown(seconds: 60)); var ran: [Command] = []
        let watch = b.context.commands.performed.sink { ran.append($0) }
        let m = macro(b, "Start", [.stageMessage("a"), .timer(t, .start), .clear(.slide), .stageMessage("b")])
        #expect(b.run(call(m))); #expect(ran == [call(m)] + m.commands); #expect(b.live.stageMessage == "b"); #expect(b.engine.run(t).phase == .running)
        #expect(b.tools.macros.lastRun?.id == m.id); #expect(b.tools.problems.items.isEmpty); withExtendedLifetime(watch) {}
    }
    @Test func findsByIdentifierThenName() {
        let b = Bench(), a = macro(b, "Lights", []), c = macro(b, "Walk in", []), all = b.ws.macros.items
        #expect(MacroLookup.find(id: a.id.lowercased(), name: "Walk in", in: all) == a) // the identifier decides
        #expect(MacroLookup.find(id: UUID().uuidString, name: "Walk in", in: all) == c); #expect(MacroLookup.find(id: "", name: " walk IN ", in: all) == c)
        #expect(MacroLookup.find(id: UUID().uuidString, name: "", in: all) == nil); #expect(MacroLookup.find(id: "", name: "  ", in: all) == nil)
    }
    @Test func songsReachTheirMacro() throws {
        let b = Bench(), d = try b.context.documents.create(named: "Song", in: b.ws.libraries[0]); macro(b, "Lights", [.stageMessage("on")])
        d.edit("Macro") { p in var a = ProAction(kind: .macro); a.macro = (UUID().uuidString, "Lights"); p.cues[0].actions.append(a) } // another computer's identifier
        #expect(b.context.commands.show(cue: d.content.cues[0].id, in: d)); #expect(b.live.stageMessage == "on"); #expect(b.live.slide != nil)
    }
    @Test func reportsAMissingMacroOnce() {
        let b = Bench(), id = UUID().uuidString
        for _ in 0..<5 { #expect(!b.run(.macro(id: id, name: "Lights"))) }
        #expect(b.tools.problems.items.map(\.title) == ["Macro “Lights” is missing"])
        b.tools.problems.dismissAll(); _ = b.run(.macro(id: id, name: "Lights")); #expect(b.tools.problems.items.isEmpty) // dismissed for this show
        _ = b.run(.macro(id: UUID().uuidString, name: "Other")); #expect(b.tools.problems.items.count == 1); macro(b, "Other", []); #expect(b.tools.problems.items.isEmpty)
    }
    @Test func survivesEndlessCalls() {
        let b = Bench(); var x = MacroSpec(name: "X"), y = MacroSpec(name: "Y"); x.commands = [.macro(id: y.id, name: ""), .stageMessage("x")]; y.commands = [.macro(id: x.id, name: ""), .macro(id: y.id, name: "")]
        b.ws.macros.items = [x, y]; #expect(b.run(call(x))); #expect(b.live.stageMessage == "x"); #expect(b.tools.problems.items.count == 2)
        #expect(MacroLookup.loops(x.id, in: b.ws.macros.items)); #expect(MacroLookup.loops(y.id, in: b.ws.macros.items)); let z = macro(b, "Z", [call(x)]); #expect(!MacroLookup.loops(z.id, in: b.ws.macros.items))
        #expect(b.run(call(x))) // works again afterwards
    }
    @Test func survivesASlideThatRunsItsOwnMacro() throws {
        let b = Bench(), d = try b.context.documents.create(named: "Song", in: b.ws.libraries[0]), cue = d.content.cues[0].id
        let m = macro(b, "Back", [.slide(presentation: d.url.path, cue: cue)]); d.edit("Macro") { p in var a = ProAction(kind: .macro); a.macro = (m.id, m.name); p.cues[0].actions.append(a) }
        #expect(b.run(call(m))); #expect(b.live.slide?.cueID == cue); #expect(b.tools.problems.items.map(\.title) == ["Macro “Back” starts itself"])
    }
    @Test func stopsMultiplyingMacros() {
        let b = Bench(); var all = (0..<14).map { MacroSpec(name: "M\($0)") }
        for i in 0..<13 { all[i].commands = Array(repeating: .macro(id: all[i + 1].id, name: ""), count: 4) } // 4¹³ runs without a limit
        all[13].commands = [.stageMessage("deep")]; b.ws.macros.items = all
        var ran = 0; let watch = b.context.commands.performed.sink { _ in ran += 1 }
        #expect(b.run(call(all[0]))); #expect(ran <= MacroRunner.limit + 1); #expect(!b.tools.problems.items.isEmpty); withExtendedLifetime(watch) {}
    }
    @Test func skipsDeletedThingsAndGoesOn() {
        let b = Bench(), m = macro(b, "Old", [.look(UUID()), .timer(UUID(), .start), .prop(UUID(), on: true), .media(MediaItem(name: "Gone", path: "/nothing.mov", kind: .video)), .stageMessage("still here")]), look = b.live.lookID
        #expect(b.run(call(m))); #expect(b.live.stageMessage == "still here"); #expect(b.live.lookID == look); #expect(b.live.media == nil); #expect(b.tools.problems.items.count == 4); _ = b.run(call(m)); #expect(b.tools.problems.items.count == 4)
    }
    @Test func everyKindHasWordsAndAStart() throws {
        let b = Bench(); _ = b.add(.countdown(seconds: 1)); macro(b, "M", []); b.ws.messages.items = [MessageSpec(name: "Hi", template: "Hi")]; b.ws.props.items = [PropSpec(name: "P", slide: Data())]; b.ws.stageLayouts.items = [StageLayoutSpec(name: "L")]
        var bin = MediaPlaylist(name: "In"); bin.items = [MediaItem(name: "Cam", path: "", kind: .input)]; b.ws.media.items = [bin]
        for k in CommandKind.allCases { let c = try #require(k.make(b.context), "\(k)"); #expect(c.kind == k); #expect(!c.summary(b.context).contains("deleted"), "\(k)"); #expect(!k.title.isEmpty); #expect(try JSONDecoder().decode(Command.self, from: JSONEncoder().encode(c)) == c) }
        #expect(Set(CommandKind.groups.flatMap(\.kinds)) == Set(CommandKind.allCases)); #expect(CommandKind.groups.flatMap(\.kinds).count == CommandKind.allCases.count)
        for k in CommandKind.allCases { #expect(NSImage(systemSymbolName: k.symbol, accessibilityDescription: nil) != nil, "\(k.symbol)") }
    }
    @Test func midiMessages() {
        for b: [UInt8] in [[0x90, 60, 100], [0x8F, 0, 0], [0xB2, 7, 127], [0xC0, 5]] { #expect(MidiMessage(b)?.bytes == b) }
        #expect(MidiMessage([0x90, 60]) == nil); #expect(MidiMessage([0xF0, 1, 2]) == nil); #expect(MidiMessage([0x90, 200, 1]) == nil); #expect(MidiMessage(.noteOn, channel: 99, first: 500, second: -5).bytes == [0x9F, 127, 0])
        #expect(MidiMessage.noteName(60) == "C4"); #expect(MidiMessage.bytes(hex: "F0 7E 7f") == [0xF0, 0x7E, 0x7F]); #expect(MidiMessage.bytes(hex: "XY") == nil)
    }
}

@MainActor @Suite struct ClearGroupsAndKeys {
    @Test func clearsItsLayersAndStopsTimelines() throws {
        let b = Bench(), d = try b.context.documents.create(named: "Song", in: b.ws.libraries[0]); var stops: [Command] = []
        b.context.commands.register { if case .timeline = $0 { stops.append($0); return true }; return false }
        var g = ClearGroupSpec(name: "Words", layers: [.slide, .messages]); b.ws.clearGroups.items.append(g)
        b.live.media = LiveMedia(MediaItem(name: "x", path: "/x", kind: .image)); #expect(b.context.commands.show(cue: d.content.cues[0].id, in: d))
        #expect(b.run(.clearGroup(g.id))); #expect(b.live.slide == nil); #expect(b.live.media != nil); #expect(stops == [.timeline(presentation: d.url.path, play: false)])
        g.stopsTimelines = false; b.ws.clearGroups.items[1] = g; _ = b.context.commands.show(cue: d.content.cues[0].id, in: d); _ = b.run(.clearGroup(g.id)); #expect(stops.count == 1)
        _ = b.run(.clearGroup(UUID())); #expect(b.tools.problems.items.count == 1); #expect(b.live.media != nil)
    }
    @Test func shortcutsRunOnceAndAreListed() {
        let b = Bench(); var m = MacroSpec(name: "Lights"); m.commands = [.stageMessage("on")]; b.ws.macros.items = [m]
        let keys = KeyShortcut(kVK_ANSI_L, [.control, .option]), f9 = KeyShortcut(kVK_F9, []), all = b.ws.clearGroups.items[0]
        b.tools.settings.config.macroShortcuts[m.id] = keys; b.tools.settings.config.clearShortcuts[all.id.uuidString] = f9
        #expect(b.tools.shortcuts.trigger(keys)); #expect(b.live.stageMessage == "on"); b.live.stageMessage = ""; #expect(b.tools.shortcuts.trigger(keys, isRepeat: true)); #expect(b.live.stageMessage == ""); #expect(!b.tools.shortcuts.trigger(KeyShortcut(kVK_ANSI_L, .command)))
        b.tools.shortcuts.buildMenu(); b.tools.shortcuts.buildMenu(); #expect(b.context.ui.menuItems.map(\.title) == ["Clear: All", "Macro: Lights"]); #expect(b.context.ui.menuItems[1].key == "l")
        b.ws.macros.items = []; b.tools.shortcuts.buildMenu(); #expect(b.context.ui.menuItems.map(\.title) == ["Clear: All"])
        #expect(b.tools.shortcuts.owner(of: f9, except: "") == "Clear: All"); #expect(b.tools.shortcuts.owner(of: f9, except: "clear/\(all.id)") == nil)
        b.context.ui.addMenu("File", "Open…", key: "o") {}; #expect(b.tools.shortcuts.owner(of: KeyShortcut(kVK_ANSI_O, .command), except: "") == "Open…"); #expect(b.tools.shortcuts.owner(of: KeyShortcut(kVK_ANSI_O, [.command, .shift]), except: "") == nil)
    }
    @Test func shortcutsReadWellAndStayOutOfTheWay() {
        #expect(KeyShortcut(kVK_ANSI_K, [.command, .shift, .capsLock]).title == "⇧⌘K"); #expect(KeyShortcut(kVK_F12, []).title == "F12"); #expect(KeyShortcut(kVK_Space, .option).title == "⌥Space")
        #expect(!KeyShortcut(kVK_ANSI_C, []).isAllowed); #expect(!KeyShortcut(kVK_ANSI_C, .shift).isAllowed); #expect(KeyShortcut(kVK_F5, []).isAllowed); #expect(!KeyShortcut(kVK_ANSI_C, .option).worksWhileTyping); #expect(KeyShortcut(kVK_ANSI_C, .control).worksWhileTyping)
    }
}

@MainActor @Suite struct Storage {
    @Test func everythingComesBack() throws {
        let root = FileManager.default.temporaryDirectory.appendingPathComponent("amvon-live-\(UUID())"); defer { try? FileManager.default.removeItem(at: root) }
        let b = Bench(root: root), t = b.add(.until(secondsFromMidnight: 36_000), overrun: true, format: .tenths); var m = MacroSpec(name: "All"); m.commands = CommandKind.allCases.compactMap { $0.make(b.context) }; b.ws.macros.items = [m]
        var c = b.tools.settings.config; c.macroShortcuts[m.id] = KeyShortcut(kVK_F8, .shift); c.clearColors["x"] = .white; c.macroCollections = ["B", "A"]; c.onePropAtATime = true; c.defaults.propAutoClear = 7; c.defaults.messageTheme = ThemeReference(theme: "a/b", slideID: "1"); c.stageNotes = [StageNote(text: "Hi", isPinned: true)]
        c.messageOptions["m"] = MessageOptions(values: ["Name": "Ann"], startsTimers: true); b.tools.settings.config = c
        b.ws.timers.save(); b.ws.macros.save(); b.tools.settings.save()
        let again = Bench(root: root); #expect(again.tools.settings.config == c); #expect(again.ws.macros.items == [m]); #expect(again.ws.timers.items.first?.id == t); #expect(again.tools.settings.style(t).format == .tenths)
    }
    @Test func acceptsOlderAndNewerFiles() throws {
        let c = try JSONDecoder().decode(LiveToolsConfig.self, from: Data(#"{"onePropAtATime":true,"future":[1,2],"defaults":{"timerSeconds":60},"timerStyles":{"A":{"format":"from the future"}}}"#.utf8))
        #expect(c.onePropAtATime); #expect(c.defaults.timerSeconds == 60); #expect(c.defaults.propTransition.duration == 0.5); #expect(c.timerStyles["A"]?.format == .automatic); #expect(c.macroShortcuts.isEmpty)
    }
}
