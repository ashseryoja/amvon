import AppKit
import ProFormat
import Testing
@testable import Core
@testable import Render
@testable import ShowUI

@MainActor @Suite struct Actions {
    let c = temporaryContext()
    let macro: MacroSpec, timer = TimerSpec(name: "Start", kind: .countdown(seconds: 300)), message = MessageSpec(name: "Car", template: "Car {number}"), prop = PropSpec(name: "Sign", slide: Data()), layout = StageLayoutSpec(name: "Words"), look = LookSpec(name: "Second")
    init() {
        var m = MacroSpec(name: "Lights"); m.commands = [.stageMessage("on")]; macro = m
        let ws = c.workspace
        ws.macros.items = [m]; ws.timers.items = [timer]; ws.messages.items = [message]; ws.props.items = [prop]; ws.stageLayouts.items = [layout]; ws.looks.items.append(look)
    }
    var stage: UUID { c.workspace.screens.items.first(where: \.isStage)!.id }
    /// Through a real file and back.
    func reread(_ a: ProAction) throws -> ProAction { var p = song("S", [("V", ["a"])]); p.change([p.cues[0].id]) { $0.add(a) }; return try p.reread().cues[0].actions[1] }

    @Test func everyKindComesBackFromTheFile() throws {
        let picture = try Sample.gradient(c.workspace.mediaURL.appendingPathComponent("p.png"))
        var all: [Command] = [.macro(id: macro.id, name: "Lights"), .clearAll, .clearGroup(c.workspace.clearGroups.items[0].id), .look(look.id), .stageLayout(screen: stage, layout: layout.id),
                              .timer(timer.id, .start), .timer(timer.id, .stop), .timer(timer.id, .reset), .prop(prop.id, on: true), .prop(prop.id, on: false), .message(message.id, tokens: ["number": "123"]), .message(message.id, tokens: [:])]
        all += [.slide, .media, .props, .messages, .announcements, .audio, .videoInput].map { .clear($0) }
        for command in all { #expect(try reread(#require(ProAction(command, in: c))).commands(in: c) == [command], "\(command)") }
        var item = MediaItem(name: "p", path: picture.path, kind: .image); item.scaling = .fit; item.isForeground = true
        guard case .media(let back)? = try reread(#require(ProAction(.media(item), in: c))).commands(in: c).first else { Issue.record("no media"); return }
        #expect(back.path == picture.path); #expect(back.kind == .image); #expect(back.scaling == .fit); #expect(back.isForeground)
        #expect(ProAction(.nextSlide, in: c) == nil); #expect(ProAction(.clear(.mask), in: c) == nil)
    }
    @Test func videoAndAudioKeepHowTheyPlay() throws {
        for (file, kind) in [("v.mov", MediaItem.Kind.video), ("a.mp3", .audio)] {
            let url = c.workspace.mediaURL.appendingPathComponent(file); try Data([0]).write(to: url)
            var i = MediaItem(name: "x", path: url.path, kind: kind); i.volume = 0.5; i.playback = kind == .video ? .loop : .stop; if kind == .video { i.inPoint = 2; i.outPoint = 9 }
            let back: MediaItem? = switch try reread(ProAction(media: i)).commands(in: c).first { case .media(let m)?: m; case .audio(let m)?: m; default: nil }
            #expect(back?.kind == kind); #expect(back?.playback == i.playback); #expect(back?.volume == 0.5); #expect(back?.inPoint == i.inPoint); #expect(back?.outPoint == i.outPoint)
        }
    }
    @Test func fieldsAreWhereProPresenterReadsThem() throws {
        let t = try reread(#require(ProAction(.timer(timer.id, .stop), in: c)))
        #expect(t.raw.int(9) == 3); #expect(t.isEnabled); #expect(t.raw.at(25, 4)?.message(1)?.string(1) == timer.id.uuidString); #expect(t.raw.at(25, 4)?.string(2) == "Start"); #expect(t.raw.message(25)?.int(2) == 1); #expect(t.raw.at(25, 10, 1)?.double(1) == 300)
        let l = try reread(#require(ProAction(.look(look.id), in: c))); #expect(l.raw.int(9) == 18); #expect(l.raw.at(37, 1)?.string(2) == "Second")
        let s = try reread(#require(ProAction(.stageLayout(screen: stage, layout: layout.id), in: c))); #expect(s.raw.int(9) == 1); #expect(s.stageAssignments.first?.layoutName == "Words"); #expect(s.stageAssignments.first?.screenID == stage.uuidString)
        let a = try reread(#require(ProAction(.clear(.announcements), in: c))); #expect(a.raw.message(26)?.int(2) == 5); #expect(a.raw.message(26)?.int(4) == 1)
        let g = try reread(#require(ProAction(.clearGroup(c.workspace.clearGroups.items[0].id), in: c))); #expect(g.raw.int(9) == 24); #expect(g.raw.at(41, 1)?.string(2) == "All")
    }
    @Test func referencesFallBackToNames() throws {
        var a = try #require(ProAction(.look(look.id), in: c)); a.raw.edit([37, 1, 1]) { $0.set(1, string: UUID().uuidString) }
        #expect(a.commands(in: c) == [.look(look.id)])
        a.raw.edit([37, 1]) { $0.set(2, string: "Gone") }; #expect(a.commands(in: c).isEmpty)
    }
    @Test func showingASlideRunsEverythingOnIt() throws {
        let picture = try Sample.gradient(c.workspace.mediaURL.appendingPathComponent("p.png")); var ran: [Command] = []
        c.commands.register { if case .timer = $0 { ran.append($0); return true }; return false }
        let p = song("S", [("V", ["a"])]), d = try open(p, in: c); let model = ShowModel(c)
        c.live.props = [UUID()]; c.live.stageMessage = ""
        for command in [Command.clear(.props), .macro(id: macro.id, name: ""), .look(look.id), .stageLayout(screen: stage, layout: layout.id), .timer(timer.id, .start), .prop(prop.id, on: true), .message(message.id, tokens: ["number": "7"]), .media(MediaFiles.item(picture)!)] { model.add(command, [d.content.cues[0].id]) }
        #expect(c.commands.show(cue: d.content.cues[0].id, in: d))
        #expect(c.live.stageMessage == "on"); #expect(c.live.lookID == look.id); #expect(c.workspace.screens.items.first(where: \.isStage)?.stageLayout == layout.id); #expect(ran == [.timer(timer.id, .start)])
        #expect(c.live.props == [prop.id]); #expect(c.live.messages.first?.tokens == ["number": "7"]); #expect(c.live.media?.item.path == picture.path); #expect(c.live.slide != nil)
    }
    @Test func switchedOffActionsRestAndLookReplacesLook() throws {
        let d = try open(song("S", [("V", ["a"])]), in: c), model = ShowModel(c), id = d.content.cues[0].id
        model.add(.look(c.workspace.looks.items[0].id), [id]); model.add(.look(look.id), [id]); #expect(d.content.cues[0].actions.filter { $0.kind == .look }.count == 1)
        model.add(.clearAll, [id]); model.add(.clear(.audio), [id]); #expect(d.content.cues[0].actions.count == 4)
        let a = d.content.cues[0].actions.first { $0.kind == .look }!
        model.toggleAction(a.id, in: id); #expect(d.content.cues[0].actions.first { $0.id == a.id }?.isEnabled == false)
        let before = c.live.lookID; c.commands.show(cue: id, in: d); #expect(c.live.lookID == before)
        model.removeAction(a.id, from: id); model.removeActions([id]); #expect(d.content.cues[0].actions.map(\.kind) == [.slide])
    }
    @Test func slidePropertiesSurviveSavingAndUnknownFieldsStay() throws {
        var p = song("S", [("V", ["a", "b"])]); let id = p.cues[0].id
        p.cues[0].raw.set(900, string: "later version"); p.cues[0].actions[0].raw.set(901, int: 7); p.groups[0].raw.set(902, int: 1)
        p.change([id]) { c in
            c.label = ProLabel("Quiet", color: ProColor(0, 0, 1)); c.hotKey = ProKey.code("Q"); c.advance = ProAdvance(.first, after: 4.5); c.isEnabled = false
            var s = c.slide!; s.transition = Core.Transition(.zoom, duration: 1.5); c.slide = s
        }
        let r = try p.reread().cue(id)!
        #expect(r.label == ProLabel("Quiet", color: ProColor(0, 0, 1))); #expect(r.hotKey == 17); #expect(r.advance == ProAdvance(.first, after: 4.5)); #expect(!r.isEnabled); #expect(r.slide?.transition == Core.Transition(.zoom, duration: 1.5))
        #expect(r.raw.int(3) == 4); #expect(r.raw.int(5) == 3); #expect(r.raw.double(13) == 4.5); #expect(r.raw.message(8)?.int(1) == 17)
        #expect(r.raw.string(900) == "later version"); #expect(r.actions[0].raw.int(901) == 7); #expect(try p.reread().groups[0].raw.int(902) == 1)
        p.change([id]) { $0.label = nil; $0.hotKey = nil; $0.advance = nil; $0.isEnabled = true }
        let back = p.cue(id)!; #expect(back.label == nil); #expect(back.hotKey == nil); #expect(back.advance == nil); #expect(back.raw.int(5) == 1); #expect(back.raw.string(900) == "later version")
    }
    @Test func messagesAskOnlyForWhatThePersonKnows() { #expect(ActionChoice.tokens("Car {number}, {number} {colour} at {clock} {clock:seconds} {clock:date} {timer:123}") == ["number", "colour"]) }
    @Test func keysHaveNamesBothWays() { for n in 1...36 { #expect(ProKey.code(ProKey.name(n)!) == n) }; #expect(ProKey.name(0) == nil); #expect(ProKey.code("Я") == nil) }
}
