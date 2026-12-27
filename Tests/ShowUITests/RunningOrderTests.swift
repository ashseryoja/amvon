import AppKit
import ProFormat
import Testing
@testable import Core
@testable import Render
@testable import ShowUI

@Suite struct RunningOrder {
    func sample() -> ProPresentation { song("S", [("Verse", ["a", "b", "c"]), ("Chorus", ["d", "e"]), ("Bridge", ["f"])]) }

    @Test func movesInsideAndBetweenGroups() throws {
        var p = sample()
        p.moveSlides([p.id("a")], to: Spot(groupID: p.groups[0].id, index: 3)); #expect(p.outline == "Verse:b,c,a Chorus:d,e Bridge:f")
        p.moveSlides([p.id("b"), p.id("a")], to: Spot(groupID: p.groups[1].id, index: 1)); #expect(p.outline == "Verse:c Chorus:d,b,a,e Bridge:f")
        #expect(try p.reread().outline == p.outline); #expect(p.cues.count == 6)
    }
    @Test func emptiedGroupsDisappearFromArrangementsToo() {
        var p = sample(); let g = p.groups.map(\.id)
        let a = p.addArrangement("A", groupIDs: [g[2], g[0], g[2], g[1]])
        p.moveSlides([p.id("f")], to: Spot(groupID: g[0], index: 0))
        #expect(p.outline == "Verse:f,a,b,c Chorus:d,e"); #expect(p.arrangement(a)!.groupIDs == [g[0], g[1]])
    }
    @Test func groupsThatWereEmptyBeforeStay() {
        var p = sample(); p.groups.append(ProGroup(name: "Later", color: .white))
        p.deleteSlides([p.id("f")])
        #expect(p.groups.map(\.name) == ["Verse", "Chorus", "Later"]); #expect(p.cues.count == 5)
    }
    @Test func copiesGetTheirOwnIdentifiers() throws {
        var p = sample(); let id = p.id("a")
        p.change([id]) { c in
            var m = ProAction(kind: .macro, name: "M"); m.macro = (id: "11111111-2222-4333-8444-555555555555", name: "M"); c.add(m)
            // The order of builds refers to a build inside the element.
            var s = c.slide!, e = s.elements[0]; e.raw.edit([2, 1]) { $0.set(1, string: "AAAAAAAA-2222-4333-8444-555555555555") }; s.elements = [e]
            s.raw.edit([1, 2]) { $0.set(1, string: "AAAAAAAA-2222-4333-8444-555555555555") }; c.slide = s
        }
        let made = p.duplicateSlides([id, p.id("b")]); #expect(p.outline == "Verse:a,b,a,b,c Chorus:d,e Bridge:f")
        let old = p.cue(id)!, new = p.cue(made[0])!
        #expect(old.id != new.id); #expect(Set(old.actions.map(\.id)).isDisjoint(with: new.actions.map(\.id))); #expect(old.slide!.id != new.slide!.id); #expect(old.slide!.elements[0].id != new.slide!.elements[0].id)
        #expect(new.actions[1].macro?.id == "11111111-2222-4333-8444-555555555555")
        let build = new.slide!.elements[0].raw.at(2, 1)?.string(1); #expect(build != "AAAAAAAA-2222-4333-8444-555555555555"); #expect(new.slide!.raw.at(1, 2)?.string(1) == build)
        #expect(new.raw.encoded().count == old.raw.encoded().count); #expect(try p.reread() == p)
    }
    @Test func groupingSplitsAndArrangementsStillPlayEverything() {
        var p = sample(); let g = p.groups.map(\.id), a = p.addArrangement("A", groupIDs: [g[0], g[1], g[0]]), before = p.words(a)
        p.assign([p.id("b")], to: NamedColor("Tag", .white, key: "T"))
        #expect(p.outline == "Verse:a Tag:b Verse:c Chorus:d,e Bridge:f"); #expect(p.words(a) == before); #expect(p.groups[1].hotKey == 20); #expect(Set(p.groups.map(\.id)).count == 5)
        #expect(p.groups[0].id == g[0])
    }
    @Test func groupingWholeGroupsRenamesAndNeighboursMerge() {
        var p = sample(); let g = p.groups.map(\.id), a = p.addArrangement("A")
        p.assign([p.id("d"), p.id("e")], to: NamedColor("Refrain", .white)); #expect(p.outline == "Verse:a,b,c Refrain:d,e Bridge:f"); #expect(p.groups[1].id == g[1])
        p.assign([p.id("d")], to: NamedColor("Verse", ProColor(0.4, 0.4, 0.45))); #expect(p.outline == "Verse:a,b,c,d Refrain:e Bridge:f"); #expect(p.words(a) == ["a", "b", "c", "d", "e", "f"])
        p.assign([p.id("d"), p.id("e"), p.id("f")], to: NamedColor("End", .white)); #expect(p.outline == "Verse:a,b,c End:d,e,f"); #expect(p.words(a) == ["a", "b", "c", "d", "e", "f"])
    }
    /// Slides take the chosen colour even behind a group that only has the same name.
    @Test func anotherColourIsAnotherGroup() throws {
        var p = sample(), green = NamedColor("Verse", ProColor(0.1, 0.7, 0.3))
        p.assign([p.id("d"), p.id("e")], to: green); #expect(p.outline == "Verse:a,b,c Verse:d,e Bridge:f"); #expect(p.groups.map { $0.color!.isNear(green.color) } == [false, true, false])
        // A colour that went through a file is still the same colour.
        p = try p.reread(); p.assign([p.id("f")], to: green); #expect(p.outline == "Verse:a,b,c Verse:d,e,f")
    }
    @Test func groupsMoveCopyAndGo() {
        var p = sample(); let g = p.groups.map(\.id), a = p.addArrangement("A", groupIDs: [g[1], g[0], g[1]])
        p.moveGroups([g[2]], to: 0); #expect(p.groups.map(\.name) == ["Bridge", "Verse", "Chorus"])
        p.moveGroups([g[2], g[0]], to: 3); #expect(p.groups.map(\.name) == ["Chorus", "Bridge", "Verse"])
        #expect(p.duplicateGroup(g[1]).count == 2); #expect(p.outline == "Chorus:d,e Chorus:d,e Bridge:f Verse:a,b,c"); #expect(p.cues.count == 8)
        p.deleteGroup(g[1]); #expect(p.words(a) == ["a", "b", "c"]); #expect(p.cues.count == 6)
    }
    @Test func arrangementsRepeatReorderAndSurviveSaving() throws {
        var p = sample(); let g = p.groups.map(\.id), a = p.addArrangement("A", groupIDs: [g[0], g[1], g[2], g[1]])
        p.selectedArrangementID = a
        #expect(p.words() == ["a", "b", "c", "d", "e", "f", "d", "e"])
        p.changeArrangement(a) { $0.move([3], before: 0) }; #expect(p.arrangement(a)!.groupIDs == [g[1], g[0], g[1], g[2]])
        p.changeArrangement(a) { $0.move([0], before: 4) }; #expect(p.arrangement(a)!.groupIDs == [g[0], g[1], g[2], g[1]])
        let copy = p.duplicateArrangement(a, name: "B"), b = try #require(copy); p.renameArrangement(a, "First"); p.deleteArrangement(b)
        let r = try p.reread(); #expect(r.arrangements.map(\.name) == ["First"]); #expect(r.words() == p.words())
        p.deleteArrangement(a); #expect(p.selectedArrangementID == nil); #expect(p.words() == ["a", "b", "c", "d", "e", "f"])
    }
    @Test @MainActor func entriesMatchTheOrderCoreShowsIn() {
        var p = sample(); let g = p.groups.map(\.id), a = p.addArrangement("A", groupIDs: [g[1], g[0], "missing", g[1]]); var cache: [String: SlideInfo] = [:]
        for order in [a, "", nil] {
            let e = ShowModel.entries(p, arrangement: order, cache: &cache)
            #expect(e.map(\.cueID) == p.sequence(arrangement: order).map(\.cue.id)); #expect(e.map(\.position) == Array(e.indices)); #expect(Set(e.map(\.id)).count == e.count)
        }
        let e = ShowModel.entries(p, arrangement: a, cache: &cache)
        #expect(e.filter(\.opensGroup).map(\.group.name) == ["Chorus", "Verse", "Chorus"]); #expect(e.last!.group.occurrence == 2)
    }
}

@Suite struct Clipboard {
    @Test func looseSlidesJoinTheGroupTheyLandIn() throws {
        let a = song("A", [("Verse", ["a", "b"]), ("Chorus", ["c", "d"])]); var b = song("B", [("Intro", ["x", "y"])])
        let clip = try #require(SlideClip([a.id("b"), a.id("c")], from: a)); #expect(clip.count == 2); #expect(clip.text == "b\n\nc")
        let made = b.paste(clip, after: b.id("x"))
        #expect(b.outline == "Intro:x,b,c,y"); #expect(Set(made).isDisjoint(with: a.cues.map(\.id))); #expect(try b.reread() == b)
    }
    @Test func completeGroupsStayGroups() throws {
        let a = song("A", [("Verse", ["a", "b"]), ("Chorus", ["c", "d"])], colors: [NamedColor("Chorus", ProColor(1, 0, 0), key: "C")])
        let clip = try #require(SlideClip([a.id("c"), a.id("d")], from: a)); var b = song("B", [("Intro", ["x"]), ("End", ["y"])])
        b.paste(clip, after: b.id("x")); #expect(b.outline == "Intro:x Chorus:c,d End:y"); #expect(b.groups[1].hotKey == 3); #expect(b.groups[1].color?.r == 1); #expect(b.groups[1].id != a.groups[1].id)
        var empty = ProPresentation(name: "E"); empty.groups = []; empty.cues = []
        empty.paste(clip, after: nil); #expect(empty.outline == "Chorus:c,d")
    }
    @Test func travelsThroughThePasteboard() throws {
        let board = NSPasteboard(name: .init("amvon-test-\(UUID())")); defer { board.releaseGlobally() }
        let a = song("A", [("Verse", ["one", "two"])]), clip = try #require(SlideClip([a.id("two")], from: a))
        clip.write(to: board); #expect(SlideClip.read(board) == clip); #expect(board.string(forType: .string) == "two")
        #expect(SlideClip([], from: a) == nil)
    }
}
