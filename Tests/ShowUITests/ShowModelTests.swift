import AppKit
import ProFormat
import SwiftUI
import Testing
@testable import Core
@testable import Render
@testable import ShowUI

@MainActor @Suite struct Showing {
    let c = temporaryContext(), model: ShowModel, d: PresentationDocument
    init() throws {
        c.workspace.groupColors.items = [NamedColor("Verse", .white, key: "V"), NamedColor("Chorus", .white, key: "C")]
        model = ShowModel(c)
        d = try open(song("S", [("Verse", ["a", "b"]), ("Chorus", ["c", "d"]), ("Verse", ["e"])]), in: c)
    }
    var live: String? { c.live.slide.flatMap { $0.slide.elements.first.map(RichText.plain) } }
    func entry(_ w: String) -> SlideEntry { model.entries.first { $0.words.contains(w) }! }

    @Test func clicksShowAndSelect() async {
        #expect(model.entries.count == 5)
        model.click(model.entries[1].id, []); #expect(live == "b"); #expect(model.selection == [model.entries[1].id])
        await settle(); #expect(model.liveID == model.entries[1].id); #expect(c.documents.selectedCues == [d.content.id("b")])
        model.click(model.entries[3].id, .shift); #expect(model.selection.count == 3); #expect(live == "b")
        model.click(model.entries[2].id, .command); #expect(model.targets() == [d.content.id("b"), d.content.id("d")])
        model.options.clickShows = false; model.click(model.entries[0].id, []); #expect(live == "b"); model.click(model.entries[0].id, [], count: 2); #expect(live == "a")
    }
    /// Going on takes the selection along, so Shift, Return and the editor start from what is on air. A choice of the operator's stays.
    @Test func theSelectionGoesAlong() async {
        model.click(entry("a").id, []); await settle(); model.step(1); await settle(); #expect(live == "b"); #expect(model.selection == [entry("b").id])
        model.click(entry("d").id, .shift); #expect(model.selection.count == 3); model.step(1); await settle(); #expect(model.selection.count == 3)
        model.options.clickShows = false; model.click(entry("e").id, []); model.step(1); await settle(); #expect(live == "d"); #expect(model.selection == [entry("e").id])
        // The editor hands back the slide it was on.
        c.documents.selectedCues = [d.content.id("b")]; await settle(); #expect(model.selection == [entry("b").id]); #expect(model.place == entry("b").id)
        c.documents.selectedCues = ["elsewhere"]; await settle(); #expect(model.selection == [entry("b").id])
    }
    /// Work in another program: a picture is moved away, brought back, and replaced by another one under its name.
    @Test func filesAreLookedAtAgain() async throws {
        let folder = FileManager.default.temporaryDirectory.appending(path: "amvon-files-" + UUID().uuidString), file = folder.appending(path: "a.png"), away = folder.appending(path: "b.png")
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true); try Data("one".utf8).write(to: file)
        model.add([ProAction(media: MediaItem(file: file)!)], [d.content.id("b")]); model.rebuild()
        let id = d.content.id("b").key; #expect(entry("b").info.media == [file]); #expect(await wait { model.facts[id] != nil }); #expect(model.facts[id]?.files == SlideFacts.Files())
        func look() { NotificationCenter.default.post(name: NSApplication.didBecomeActiveNotification, object: nil) }
        try FileManager.default.moveItem(at: file, to: away); look(); #expect(await wait { model.facts[id]?.missing == ["a.png"] })
        try FileManager.default.moveItem(at: away, to: file); look(); #expect(await wait { model.facts[id]?.missing == [] }); #expect(model.facts[id]?.files.replaced == 0)
        try Data("another".utf8).write(to: file); look(); #expect(await wait { model.facts[id]?.files.replaced == 1 })
        let i = entry("b").info; #expect(Thumbnails.key(i, nil, true, 200) != Thumbnails.key(i, nil, true, 200, replaced: 1))
    }
    @Test func spaceAndArrowsWalkAndSkipDisabled() {
        model.setEnabled(false, [d.content.id("b")]); model.rebuild()
        model.step(1); #expect(live == "a"); model.step(1); #expect(live == "c"); model.step(-1); #expect(live == "a")
        model.show(entry("e")); model.step(1); #expect(live == "e")
        #expect(!model.show(entry("b"))); #expect(live == "e")
    }
    @Test func aNewlyOpenedPresentationStartsFromTheSelectedSlide() async throws {
        model.step(1); #expect(live == "a")
        _ = try open(song("T", [("Verse", ["x", "y", "z"])]), in: c); #expect(model.liveID == nil)
        await settle(); #expect(model.liveElsewhere == d.url)
        model.step(-1); #expect(live == "a") // back does not jump into the new one
        model.select(model.entries[1].id); model.step(1); #expect(live == "y"); model.step(1); #expect(live == "z")
    }
    @Test func groupKeysGoThroughRepeats() async {
        #expect(model.press("C")); #expect(live == "c"); await settle()
        #expect(model.press("V")); #expect(live == "e"); await settle()
        #expect(model.press("V")); #expect(live == "a"); #expect(!model.press("Z"))
        model.setHotKey(ProKey.code("V"), [d.content.id("d")]); model.rebuild(); #expect(model.press("V")); #expect(live == "d")
        // The badge shows the key that works, also when it comes from the workspace, and follows the settings.
        #expect(model.entries[2].group.key == "C"); c.workspace.groupColors.items[1].key = "R"; await settle(); #expect(model.entries[2].group.key == "R"); #expect(model.press("R")); #expect(!model.press("C"))
    }
    @Test func thumbnailsFollowTheLook() async throws {
        // Slides are shown as they are in the file until the operator asks for the theme of the Look.
        #expect(model.theme == nil); #expect(!model.options.usesTheme)
        // A theme with one narrow strip for the words, so that long words do not fit any more.
        var t = ProTheme(), s = ProSlide(size: ProSize(1920, 1080)); s.elements = [ProElement(name: "Words", frame: ProRect(100, 900, 400, 60), rtf: rtf("Words", size: 60))]
        var part = ProTheme.Slide(raw: s.raw); part.name = "Strip"; t.slides = [part]
        let folder = c.workspace.themesURL.appendingPathComponent("Narrow"); try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true); try t.encoded().write(to: folder.appendingPathComponent("Theme"))
        d.edit("Type") { p in p.change([p.cues[0].id]) { var x = $0.slide!; x.elements[0].rtf = rtf("Many words that will never fit into one narrow strip"); $0.slide = x } }; model.rebuild()
        let id = model.entries[0].cueID.key; #expect(await wait { model.facts[id]?.overflows == false })
        c.workspace.looks.items[0].screens[model.previewScreen!, default: .init()].theme = ThemeReference(theme: "Narrow", slideID: t.slides[0].id); c.live.lookID = c.workspace.looks.items[0].id
        await settle(); #expect(model.theme == nil)
        model.options.usesTheme = true
        #expect(await wait { model.theme != nil }); #expect(await wait { model.facts[id]?.overflows == true })
        model.options.usesTheme = false; #expect(model.theme == nil); #expect(await wait { model.facts[id]?.overflows == false })
    }
    /// Earlier versions wrote this option on every quit, chosen or not.
    @Test func oldThemeOptionIsNotRead() throws {
        let old = try JSONDecoder().decode(ShowOptions.self, from: Data(#"{"usesTheme":true,"size":300}"#.utf8)); #expect(!old.usesTheme); #expect(old.size == 300)
        var o = ShowOptions(); o.usesTheme = true; #expect(try JSONDecoder().decode(ShowOptions.self, from: JSONEncoder().encode(o)) == o)
    }
    @Test func numbersAndKeysOfTheKeyboard() {
        let keys = ShowKeys(model)
        #expect(keys.press(21)); #expect(model.typed == "4"); #expect(keys.press(36)); #expect(live == "d"); #expect(model.typed == "")
        #expect(keys.press(18)); #expect(keys.press(51)); #expect(model.typed == "")                       // 1, delete
        #expect(keys.press(23)); #expect(keys.press(53)); #expect(model.typed == ""); #expect(live == "d") // 5, Escape
        #expect(keys.press(8)); #expect(live == "c")                                                      // C by position, whatever the layout
        #expect(keys.press(49)); #expect(live == "d"); #expect(keys.press(123)); #expect(live == "c"); #expect(keys.press(115)); #expect(live == "a")
        #expect(!keys.press(9, shift: true)); #expect(!keys.press(96))
        model.setHotKey(ProKey.code("5"), [d.content.id("b")]); model.rebuild(); #expect(keys.press(23)); #expect(live == "b")
        model.selection = []; #expect(!keys.press(51)); #expect(d.content.cues.count == 5)
    }
    /// Delete works where the last click was.
    @Test func deleteStaysInTheListThatWasClicked() async {
        let keys = ShowKeys(model), lib = model.library, list = lib.addPlaylist("Plan").id; lib.insert([d.url, d.url], in: list); let ids = lib.playlist(list)!.items.map(\.id.uuidString)
        func open(_ n: Int) { if lib.pick(ids[n], in: ids, []) { lib.open(lib.playlist(list)!.items[n], in: list) } }
        open(0); #expect(!model.selection.isEmpty || model.entries.count == 5); #expect(keys.press(51)); #expect(lib.playlist(list)?.items.count == 1); #expect(d.content.cues.count == 5)
        #expect(keys.press(51)); #expect(lib.playlist(list)?.items.count == 1); #expect(d.content.cues.count == 5) // nothing is picked any more
        lib.choose(.library(c.workspace.libraries[0].url)); _ = lib.pick(d.url.path, in: [d.url.path], []); lib.open(d.url); #expect(keys.press(51)); #expect(await wait { model.sheet != nil }); #expect(FileManager.default.fileExists(atPath: d.url.path))
        model.click(model.entries[0].id, []); #expect(keys.press(51)); #expect(d.content.cues.count == 4)
    }
    @Test func keysStayOutOfTextFieldsAndOtherModes() {
        let keys = ShowKeys(model), w = NSWindow(contentRect: .init(x: 0, y: 0, width: 300, height: 200), styleMask: [.titled], backing: .buffered, defer: false); w.isReleasedWhenClosed = false
        let field = NSTextField(frame: .init(x: 0, y: 0, width: 100, height: 24)), stand = SlideResponder(); stand.model = model; w.contentView?.addSubview(field); w.contentView?.addSubview(stand)
        func space(_ m: NSEvent.ModifierFlags = []) -> NSEvent { NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: m, timestamp: 0, windowNumber: w.windowNumber, context: nil, characters: " ", charactersIgnoringModifiers: " ", isARepeat: false, keyCode: 49)! }
        w.makeFirstResponder(stand); #expect(model.window === w); #expect(keys.take(space())); #expect(live == "a")
        #expect(!keys.take(space(.command)))
        w.makeFirstResponder(field); #expect(!keys.take(space())); #expect(live == "a")
        w.makeFirstResponder(stand); c.ui.mode = "edit"; #expect(!keys.take(space())); #expect(live == "a")
    }
    @Test func aListThatWasClickedKeepsItsKeys() {
        let keys = ShowKeys(model), w = NSWindow(contentRect: .init(x: 0, y: 0, width: 300, height: 200), styleMask: [.titled], backing: .buffered, defer: false); w.isReleasedWhenClosed = false
        let list = ListKeyView(), stand = SlideResponder(); stand.model = model; w.contentView?.addSubview(list); w.contentView?.addSubview(stand); w.initialFirstResponder = stand
        func key(_ c: UInt16) -> NSEvent { NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: [], timestamp: 0, windowNumber: w.windowNumber, context: nil, characters: "", charactersIgnoringModifiers: "", isARepeat: false, keyCode: c)! }
        w.makeFirstResponder(list); for c in [51, 123, 124, 125, 126, 36, 53] as [UInt16] { #expect(!keys.take(key(c))) }; #expect(live == nil && d.content.cues.count == 5, "Delete in the media must not reach the slides")
        #expect(keys.take(key(49))); #expect(live == "a", "Space goes on driving the show")
        ListKeys.giveBack(w); #expect(w.firstResponder === stand && keys.take(key(124))); #expect(live == "b")
    }
    @Test func announcementsLeaveTheMainSlideAlone() async {
        model.show(entry("a")); model.show(entry("c"), asAnnouncement: true)
        #expect(live == "a"); #expect(c.live.announcement?.cueID == d.content.id("c")); await settle(); #expect(model.announcedID == entry("c").id); #expect(model.liveID == entry("a").id)
    }
    @Test func aPresentationCanBeAnAnnouncement() async throws {
        let news = try open(song("News", [("Intro", ["n", "m"]), ("Verse", ["o", "p"])]), in: c); var announced: String? { c.live.announcement.flatMap { $0.slide.elements.first.map(RichText.plain) } }
        c.documents.current = d; model.show(entry("b")); c.documents.current = news; #expect(!model.announces)
        model.library.setAnnouncement(true, [news.url]); #expect(model.announces); #expect(model.library.isAnnouncement(news.url)); #expect(!model.library.isAnnouncement(d.url)); #expect(live == "b")
        // Space, keys and clicks work on the announcements; the song stays below.
        model.step(1); #expect(announced == "n"); model.step(1); #expect(announced == "m"); await settle(); #expect(model.announcedID == model.entries[1].id); #expect(model.liveID == nil); #expect(model.currentID == model.entries[1].id)
        #expect(model.press("V")); #expect(announced == "o"); model.click(model.entries[3].id, []); #expect(announced == "p"); model.step(1); #expect(announced == "p"); model.step(-1); #expect(announced == "o"); #expect(live == "b")
        model.show(model.entries[0], asAnnouncement: false); #expect(live == "n"); #expect(announced == "o")
        // Back at the song, Space goes on there.
        c.documents.current = d; model.show(entry("b")); await settle(); #expect(model.announcedURL == news.url); model.step(1); #expect(live == "c"); #expect(announced == "o")
        // Undo works as for every other change, and the lists follow.
        c.documents.current = news; news.undo.undo(); await settle(); #expect(!model.announces); #expect(!model.library.isAnnouncement(news.url))
    }
    @Test func severalFilesBecomeAnnouncementsAtOnce() async throws {
        let others = try ["X", "Y"].map { n in try open(song(n, [("Verse", ["x"])]), in: c).url }; c.documents.current = d
        func inFile(_ u: URL) throws -> Bool { try ProPresentation(data: Data(contentsOf: u)).isAnnouncement }
        model.library.setAnnouncement(true, others); #expect(try others.allSatisfy(inFile)); #expect(others.allSatisfy(model.library.isAnnouncement)); #expect(!model.announces)
        model.library.setAnnouncement(false, [others[0]]); #expect(try !inFile(others[0])); #expect(try inFile(others[1])); #expect(!model.library.isAnnouncement(others[0]))
        // A file that arrives as an announcement is marked without being opened.
        var p = song("Z", [("Verse", ["z"])]); p.isAnnouncement = true; let z = c.workspace.libraries[0].url.appendingPathComponent("Z.pro"); try p.encoded().write(to: z)
        model.library.refresh(); #expect(await wait { model.library.isAnnouncement(z) }); #expect(model.library.isAnnouncement(others[1])); #expect(c.documents.opened(z) == nil)
    }
    @Test func editingAnAnnouncementOnAirFollows() async throws {
        model.library.setAnnouncement(true, [d.url]); model.show(entry("c")); await settle()
        model.duplicate([d.content.id("a")]); await settle(); #expect(c.live.announcement?.index == 3); #expect(c.live.announcement?.total == 6)
        d.edit("Type") { p in p.change([p.id("c")]) { var x = $0.slide!; x.elements[0].rtf = rtf("new"); $0.slide = x } }; await settle(); #expect(c.live.announcement?.slide.elements.first.map(RichText.plain) == "new"); #expect(c.live.slide == nil)
    }
    @Test func sizeAndEndOfMediaOnSlides() async throws {
        let url = try Sample.gradient(c.workspace.root.appendingPathComponent("p.png")), a = d.content.id("a"), b = d.content.id("b")
        func item(_ n: String) -> MediaItem { MediaItem(file: url)! }
        model.attach([item("p"), item("p")], to: entry("a").id); model.attach([MediaItem(name: "v", path: "/nowhere/v.mov", kind: .video)], to: entry("c").id); model.rebuild()
        #expect(model.media(on: [a, d.content.id("c")]).map(\.kind) == [.image, .video]); #expect(model.media(on: [d.content.id("d")]).isEmpty)
        model.show(entry("a")); #expect(c.live.media?.item.scaling == .fill); let stamp = c.live.media?.stamp
        model.changeMedia(.image, on: [a, b]) { $0.scaling = .stretch }; model.rebuild()
        #expect(model.media(on: [a]).first?.scaling == .stretch); #expect(model.media(on: [b]).first?.scaling == .stretch); #expect(c.live.media?.item.scaling == .stretch); #expect(c.live.media?.stamp == stamp)
        #expect(d.undo.canUndo); model.changeMedia(.video, on: [d.content.id("c")]) { MediaEnd.hold.apply(to: &$0) }; #expect(MediaEnd(d.content.cue(d.content.id("c"))!.actions.compactMap(\.mediaItem)[0]) == .hold)
        // A file of the bin has one setting everywhere.
        var bin = MediaPlaylist(name: "Bin"); bin.items = [item("p")]; c.workspace.media.items = [bin]
        model.changeMedia(.image, on: [a]) { $0.scaling = .fit }; #expect(c.workspace.media.items[0].items[0].scaling == .fit); #expect(model.binItem(url.path)?.scaling == .fit); #expect(model.media(on: [b]).first?.scaling == .fit)
    }
    /// Slides and the bin change together, so one ⌘Z takes back both; from a playlist only the bin changes.
    @Test func changesOfTheBinCanBeUndone() async throws {
        let url = try Sample.gradient(c.workspace.mediaURL.appendingPathComponent("u.png")); var i = MediaItem(name: "u", path: url.path, kind: .image); i.scaling = .fill; var bin = MediaPlaylist(name: "Bin"); bin.items = [i]; c.workspace.media.items = [bin]
        model.attach([i], to: entry("a").id); model.rebuild(); await settle()
        var inBin: MediaScaling { c.workspace.media.items[0].items[0].scaling }; var onSlide: MediaScaling? { d.content.cue(d.content.id("a"))?.actions.compactMap(\.mediaItem).first?.scaling }
        model.changeMedia(.image, on: [d.content.id("a")]) { $0.scaling = .stretch }; await settle(); #expect(inBin == .stretch && onSlide == .stretch)
        #expect(c.undo.undo(with: d.undo)); await settle(); #expect(inBin == .fill && onSlide == .fill); #expect(c.undo.redo(with: d.undo)); await settle(); #expect(inBin == .stretch && onSlide == .stretch)
        model.changeBin([url.path]) { $0.scaling = .fit }; await settle(); #expect(inBin == .fit); #expect(c.undo.undo(with: d.undo)); #expect(inBin == .stretch && onSlide == .stretch)
    }
    @Test func repeatedGroupsAreSeparatePlaces() async {
        let g = d.content.groups.map(\.id); model.newArrangement("A"); model.editArrangement("Change") { $0 = [g[1], g[0], g[1]] }; model.rebuild()
        #expect(model.entries.map { $0.words } == ["c", "d", "a", "b", "c", "d"])
        model.show(model.entries[4]); await settle(); #expect(model.liveID == model.entries[4].id); #expect(c.live.slide?.index == 4)
        model.step(1); #expect(c.live.slide?.index == 5); #expect(model.targets(model.entries[4].id) == [d.content.id("c")])
        model.removeFromArrangement(0); model.rebuild(); #expect(model.entries.map { $0.words } == ["a", "b", "c", "d"])
        await settle(); #expect(c.live.slide?.index == 3)
        model.deleteArrangement(); #expect(model.entries.count == 5); #expect(d.content.arrangements.isEmpty)
    }
    @Test func editingWhatIsOnAirFollows() async {
        model.show(entry("c")); await settle(); let stamp = c.live.slide!.stamp
        model.duplicate([d.content.id("a")]); await settle()
        #expect(c.live.slide?.index == 3); #expect(c.live.slide?.total == 6); #expect(c.live.slide?.stamp == stamp)
        func write(_ s: String) { d.edit("Type") { p in p.change([p.id("c")]) { var x = $0.slide!; x.elements[0].rtf = rtf(s); $0.slide = x } } }
        let old = d.content; write("new words"); await settle(); #expect(live == "new words"); #expect(c.live.slide?.stamp != stamp); #expect(c.live.slide?.slide.transition?.kind == .cut)
        d.edit("Back") { $0 = old }; await settle(); #expect(live == "c")
        model.options.updatesLive = false; write("later"); await settle(); #expect(live == "c")
        model.options.updatesLive = true; model.delete([d.content.id("later")]); await settle(); #expect(live == "c") // deleting does not black out the screen
    }
    @Test func editsUndoAsOneStep() {
        let before = d.content
        model.delete([d.content.id("a"), d.content.id("d")]); #expect(d.content.outline == "Verse:b Chorus:c Verse:e"); #expect(model.selection.count == 1)
        d.undo.undo(); #expect(d.content == before); d.undo.redo(); #expect(d.content.cues.count == 3)
    }
    @Test func dropsMoveSlidesAndGroups() {
        let e = model.entries
        model.drop([e[0].id], at: .after(e[2].id), copying: false); #expect(d.content.outline == "Verse:b Chorus:c,a,d Verse:e"); #expect(model.selection.count == 1)
        d.undo.undo(); model.rebuild()
        model.drop([e[2].id, e[3].id], at: .before(e[0].id), copying: false); #expect(d.content.outline == "Chorus:c,d Verse:a,b Verse:e")
        d.undo.undo(); model.rebuild()
        model.drop([e[0].id], at: .before(e[4].id), copying: true); #expect(d.content.outline == "Verse:a,b Chorus:c,d Verse:a,e")
        d.undo.undo(); model.rebuild()
        model.drop([e[0].id, e[1].id], at: .before(e[1].id), copying: false); #expect(d.content.outline == "Verse:a,b Chorus:c,d Verse:e")
    }
    @Test func wholeGroupsMoveInsideAnArrangement() {
        let g = d.content.groups.map(\.id); model.newArrangement("A"); model.editArrangement("x") { $0 = [g[0], "gone", g[1], g[2]] }; model.rebuild()
        let e = model.entries; model.drop([e[4].id], at: .before(e[0].id), copying: false); model.rebuild()
        #expect(model.entries.map { $0.words } == ["e", "a", "b", "c", "d"]); #expect(d.content.groups.map(\.id) == g) // the file's own order stays
    }
    @Test func addCutPasteAndGroup() {
        let board = NSPasteboard(name: .init("amvon-test-\(UUID())")); defer { board.releaseGlobally() }
        model.select(entry("c").id); model.addSlide(); #expect(d.content.groups[1].cueIDs.count == 3); #expect(model.targets() == [d.content.groups[1].cueIDs[1]])
        model.delete(model.targets()); model.select(entry("a").id)
        model.cut(model.targets(), to: board); #expect(d.content.outline == "Verse:b Chorus:c,d Verse:e"); #expect(model.canPaste(board))
        model.paste(after: entry("d").id, from: board); #expect(d.content.outline == "Verse:b Chorus:c,d,a Verse:e")
        model.selectGroup(entry("c")); #expect(model.selection.count == 3)
        model.assign(model.targets(), to: NamedColor("Tag", .white)); #expect(d.content.outline == "Verse:b Tag:c,d,a Verse:e")
    }
    /// The way a song without groups gets them: from the top down.
    @Test func aGroupReachesToTheEnd() throws {
        let green = NamedColor("Verse 2", ProColor(0.1, 0.7, 0.3)), red = NamedColor("Chorus 2", ProColor(0.8, 0.1, 0.2)), before = d.content.groups.map(\.name)
        model.assign(from: entry("b").id, to: green); #expect(d.content.outline == "Verse:a Verse 2:b,c,d,e"); #expect(model.entries.map(\.group.color).dropFirst().allSatisfy { $0!.isNear(green.color) })
        // One slide stays selected, so the next one further down is a new beginning and not part of a selection.
        #expect(model.targets() == [d.content.id("b")] && model.targets(entry("d").id) == [d.content.id("d")])
        model.assign(from: entry("d").id, to: red); #expect(d.content.outline == "Verse:a Verse 2:b,c Chorus 2:d,e")
        model.assign(from: entry("e").id, to: green); #expect(d.content.outline == "Verse:a Verse 2:b,c Chorus 2:d Verse 2:e")
        model.assign(from: entry("a").id, to: red); #expect(d.content.outline == "Chorus 2:a,b,c,d,e"); #expect(d.content.cues.count == 5 && before.count == 3)
        // Only the slides that were chosen, when there are several, or the one that was asked for.
        model.assign([d.content.id("c")], to: green); #expect(d.content.outline == "Chorus 2:a,b Verse 2:c Chorus 2:d,e")
    }
    @Test func groupingIsOneStepBack() {
        let was = d.content.outline; model.assign(from: entry("b").id, to: NamedColor("Tag", .white)); d.undo.undo(); model.rebuild(); #expect(d.content.outline == was)
    }
    /// Groups behind the slide may play before it as well, so an arrangement keeps its order.
    @Test func inAnArrangementAGroupEndsWithItsGroup() {
        let g = d.content.groups.map(\.id); model.newArrangement("A"); model.editArrangement("x") { $0 = [g[0], g[1], g[0], g[2]] }; model.rebuild(); let words = model.entries.map(\.words)
        model.assign(from: entry("d").id, to: NamedColor("Tag", .white)); #expect(d.content.outline == "Verse:a,b Chorus:c Tag:d Verse:e"); #expect(model.entries.map(\.words) == words)
    }
    @Test func mediaGoesToFollowingSlidesAndReplacesTheOldBackground() throws {
        let urls = try (1...3).map { try Sample.gradient(c.workspace.mediaURL.appendingPathComponent("\($0).png")) }, items = urls.compactMap(MediaItem.init(file:))
        #expect(ProSize(of: urls[0], .image) == ProSize(1600, 900)); #expect(MediaItem(file: URL(fileURLWithPath: "/a/b.txt")) == nil)
        #expect(model.attach(Array(items[0...1]), to: entry("b").id)); model.rebuild()
        #expect(entry("b").words == "b"); #expect(d.content.cues[1].actions.count == 2); #expect(d.content.cues[2].actions.count == 2); #expect(d.content.cues[0].actions.count == 1)
        model.attach([items[2]], to: entry("b").id); #expect(d.content.cues[1].actions.count == 2)
        c.commands.show(cue: d.content.cues[1].id, in: d); #expect(c.live.media?.item.path == urls[2].path)
    }
    @Test func outsideChangesAndTroubleAreHandled() async throws {
        model.setEnabled(false, [d.content.id("a")]); #expect(d.hasUnsavedChanges)
        var other = d.content; other.name = "Changed elsewhere"; other.raw.set(950, string: "keep"); try other.encoded().write(to: d.url)
        try FileManager.default.setAttributes([.modificationDate: Date().addingTimeInterval(5)], ofItemAtPath: d.url.path)
        d.saveNow(); await settle(); #expect(model.problem != nil); #expect(d.hasUnsavedChanges)
        model.saveCopy(); await settle()
        let copy = try #require(c.documents.current); #expect(copy !== d); #expect(copy.url.lastPathComponent == "S copy.pro"); #expect(copy.content.cues[0].isEnabled == false); #expect(copy.content.name == "S copy"); #expect(copy.content.id != d.content.id)
        #expect(d.content.name == "Changed elsewhere"); #expect(d.lastError == nil); #expect(try ProPresentation(data: Data(contentsOf: d.url)).raw.string(950) == "keep"); #expect(model.problem == nil)
    }
    @Test func reloadTakesTheVersionOnDisk() async throws {
        model.setEnabled(false, [d.content.id("a")]); var other = d.content; other.name = "Theirs"; other.cues[0].isEnabled = true; try other.encoded().write(to: d.url)
        try FileManager.default.setAttributes([.modificationDate: Date().addingTimeInterval(5)], ofItemAtPath: d.url.path); d.saveNow(); #expect(d.lastError != nil)
        model.reloadFromDisk(); await settle(); #expect(model.problem == nil); #expect(d.content.name == "Theirs"); #expect(model.entries[0].info.isEnabled)
    }
}

@MainActor @Suite struct Advancing {
    let c = temporaryContext(), model: ShowModel, advance: AutoAdvance, d: PresentationDocument
    init() throws { model = ShowModel(c); advance = AutoAdvance(c); d = try open(song("S", [("V", ["a", "b", "c"])]), in: c) }
    var at: Int? { c.live.slide?.index }

    @Test func runsThroughAndLoops() async {
        model.setAdvance(0.15, nil, loop: true); model.rebuild()
        #expect(d.content.cues.map { $0.advance?.target } == [.next, .next, .first])
        model.show(model.entries[0]); #expect(advance.slide?.seconds == 0.15)
        #expect(await wait { at == 1 }); #expect(await wait { at == 2 }); #expect(await wait { at == 0 })
        c.live.clear(.slide); #expect(advance.slide == nil)
    }
    @Test func stopsAtTheEndAndWhilePaused() async {
        model.setAdvance(0.1, nil, loop: false); model.rebuild(); advance.isPaused = true
        model.show(model.entries[1]); await settle(0.25); #expect(at == 1); #expect(advance.slide == nil)
        advance.isPaused = false; #expect(await wait { at == 2 }); await settle(0.25); #expect(at == 2)
    }
    @Test func goingBySlideRestartsTheClockAndOneSlideCanWait() async {
        model.setAdvance(0.3, [d.content.id("a")], loop: false); model.rebuild(); model.show(model.entries[0]); await settle(0.1)
        model.show(model.entries[2]); #expect(advance.slide == nil); await settle(0.35); #expect(at == 2)
        model.setAdvance(nil, nil, loop: false); #expect(d.content.cues.allSatisfy { $0.advance == nil })
    }
    @Test func announcementsAdvanceBesideTheMainSlide() async {
        model.setAdvance(0.1, [d.content.id("a"), d.content.id("b")], loop: false); model.rebuild(); model.show(model.entries[2]); model.show(model.entries[0], asAnnouncement: true)
        #expect(await wait { c.live.announcement?.index == 2 }); #expect(at == 2)
    }
}

@MainActor @Suite struct Speed {
    @Test func threeHundredSlides() async throws {
        let c = temporaryContext(), model = ShowModel(c), clock = ContinuousClock()
        let d = try open(song("Long", (1...30).map { g in ("Verse \(g)", (1...10).map { "Slide \(g) \($0)\nsecond line of words" }) }), in: c)
        #expect(model.entries.count == 300); #expect(await wait(20) { model.facts.count == 300 })
        let edit = clock.measure { for _ in 0..<10 { model.toggleEnabled([d.content.cues[5].id]); model.rebuild() } } / 10
        let show = clock.measure { for i in 0..<20 { model.show(model.entries[i]) } } / 20
        print("edit \(edit), show \(show)")
        #expect(edit < .milliseconds(120)); #expect(show < .milliseconds(60))
    }
}

/// The small window for fixing words belongs to another module; here is what asks for it.
@MainActor @Suite struct AsksForQuickEdit {
    @Test(arguments: ShowOptions.Style.allCases) func theSlideSaysWhereItIs(_ style: ShowOptions.Style) async throws {
        let c = temporaryContext(), model = ShowModel(c); model.options.style = style; model.options.size = 220
        let d = try open(song("S", [("V", (1...40).map { "line \($0)" })]), in: c); var asked: [(cue: String, place: CGRect, window: NSWindow)] = [], rooms: [CGRect] = []
        let e = model.entries[2]; model.quickEdit(e.id); #expect(model.quick == nil); #expect(!model.canQuickEdit(e))
        c.quickEdit = { cue, doc, place, room, w in #expect(doc === d); asked.append((cue, place, w)); rooms.append(room) }
        let w = NSWindow(contentRect: CGRect(x: -6000, y: -6000, width: 900, height: 600), styleMask: [.borderless], backing: .buffered, defer: false); w.isReleasedWhenClosed = false
        w.contentView = NSHostingView(rootView: SlideBoard(model: model).frame(width: 900, height: 600)); w.orderBack(nil); w.layoutIfNeeded(); defer { w.contentView = nil; w.close() }
        model.quickEdit(e.id); try #require(await wait { asked.count == 1 }); #expect(model.quick == nil && model.selection == [e.id]); #expect(asked[0].cue == e.cueID && asked[0].window === w)
        #expect(w.frame.contains(asked[0].place)); #expect(abs(asked[0].place.width / asked[0].place.height - 16 / 9) < 0.01)
        // A slide far below comes into sight first. Again and again works too, and nothing was shown.
        let far = model.entries[37]; model.quickEdit(far.id); try #require(await wait { asked.count == 2 }); #expect(asked[1].cue == far.cueID && w.frame.contains(asked[1].place))
        model.quickEdit(); try #require(await wait { asked.count == 3 }); #expect(asked[2].cue == far.cueID && asked[2].place == asked[1].place); #expect(c.live.slide == nil); #expect(rooms.allSatisfy { w.frame.contains($0) && $0.width > 800 })
    }
    @Test func onlySlidesWithWordsInTheSlidesMode() async throws {
        let c = temporaryContext(), model = ShowModel(c); c.quickEdit = { _, _, _, _, _ in }; let d = try open(song("S", [("V", ["a", "b"])]), in: c); d.edit("Empty") { $0.cues[1].slide!.elements = [] }
        #expect(await wait { model.entries.count == 2 && !model.canQuickEdit(model.entries[1]) }); #expect(model.canQuickEdit(model.entries[0])); model.quickEdit(model.entries[1].id); #expect(model.quick == nil)
        c.ui.mode = "bible"; model.quickEdit(model.entries[0].id); #expect(model.quick == nil); c.ui.mode = "show"; model.quickEdit(model.entries[0].id); #expect(model.quick?.id == model.entries[0].id)
    }
}
