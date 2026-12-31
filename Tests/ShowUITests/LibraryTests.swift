import AppKit
import ProFormat
import SwiftUI
import Testing
@testable import Core
@testable import Render
@testable import ShowUI

@MainActor @Suite struct Files {
    let c = temporaryContext(), model: ShowModel
    var lib: LibraryModel { model.library }
    var files: LibraryFiles { lib.files }
    var main: Library { c.workspace.libraries[0] }
    init() throws { model = ShowModel(c); _ = model.library }

    @Test func newPresentationOpensAndNeverOverwrites() throws {
        lib.create("Song: one/two", in: main, size: ProSize(1280, 720))
        let d = try #require(model.document); #expect(d.url.lastPathComponent == "Song- one-two.pro"); #expect(d.content.cues[0].slide?.size == ProSize(1280, 720)); #expect(model.selection.count == 1)
        lib.create("Song: one/two", in: main, size: ProSize(1280, 720)); #expect(model.document?.url.lastPathComponent == "Song- one-two 2.pro"); #expect(lib.presentations.count == 2)
        #expect(throws: LibraryError.self) { try LibraryFiles.clean(" / ".replacingOccurrences(of: "/", with: "")) }; #expect(try LibraryFiles.clean("..hidden") == "hidden")
    }
    /// The first slide can be typed on at once, and a new one looks like the slide beside it.
    @Test func newSlidesHaveBoxesForTheWords() throws {
        lib.create("Fresh", in: main, size: ProSize(1280, 720)); let first = try #require(model.document?.content.cues[0].slide)
        #expect(first.wordBoxes.count == 1); #expect(first.elements.map(RichText.plain) == [""]); #expect(first.elements[0].frame.x + first.elements[0].frame.width < 1280)
        let d = try open(song("S", [("V", ["a"])]), in: c); d.edit("Notes") { $0.change([$0.cues[0].id]) { var s = $0.slide!; s.elements.append(ProElement(name: "Plate", frame: ProRect(0, 0, 50, 50))); s.notesRTF = rtf("note"); $0.slide = s } }
        model.addSlide(); let new = try #require(model.targets().first.flatMap(d.content.cue)?.slide), old = d.content.cues[0].slide!
        #expect(new.elements.map(\.frame) == [old.elements[0].frame]); #expect(new.elements.map(RichText.plain) == [""]); #expect(new.elements[0].id != old.elements[0].id); #expect(new.notesRTF == nil)
        #expect((RichText.baseAttributes(new.elements[0])[.font] as? NSFont)?.pointSize == 90)
    }
    @Test func renamedFilesAreFollowedEverywhere() async throws {
        let d = try open(song("Old", [("V", ["a", "b"])]), in: c); var list = Playlist(name: "P")
        list.items = [lib.entry(d.url)!, PlaylistItem(name: "My title", content: .presentation(path: d.url.path, arrangement: "X"))]; c.workspace.playlists.items = [list]
        c.commands.show(cue: d.content.cues[0].id, in: d); d.edit("Unsaved") { $0.cues[1].isEnabled = false }
        let to = try files.rename(d.url, to: "New"); await settle()
        #expect(!FileManager.default.fileExists(atPath: d.url.path)); #expect(c.documents.current?.url.lastPathComponent == "New.pro"); #expect(c.documents.current?.content.name == "New"); #expect(c.documents.current?.content.cues[1].isEnabled == false)
        #expect(c.live.slide?.document == c.documents.current?.url); #expect(model.liveID == model.entries[0].id)
        let items = c.workspace.playlists.items[0].items; #expect(items.map(\.name) == ["New", "My title"]); #expect(items[1].content == .presentation(path: to.standardizedFileURL.path, arrangement: "X"))
        #expect(c.commands.run(.nextSlide) == false) // the only other slide is off
        _ = try open(song("Taken", [("V", ["a"])]), in: c); #expect(throws: LibraryError.self) { try files.rename(to, to: "Taken") }
        #expect(try files.rename(to, to: "NEW").lastPathComponent == "NEW.pro")
    }
    @Test func moveDuplicateAndLibraries() throws {
        let other = try files.createLibrary("Second"); #expect(throws: LibraryError.self) { try files.createLibrary("Second") }
        let d = try open(song("S", [("V", ["a"])]), in: c), to = try files.move(d.url, to: other); #expect(to.deletingLastPathComponent().lastPathComponent == "Second"); #expect(c.documents.current?.url.standardizedFileURL == to.standardizedFileURL)
        let copy = try files.duplicate(to); #expect(copy.lastPathComponent == "S copy.pro")
        let a = try ProPresentation(data: Data(contentsOf: to)), b = try ProPresentation(data: Data(contentsOf: copy)); #expect(a.id != b.id); #expect(b.name == "S copy"); #expect(a.cues == b.cues)
        let renamed = try files.renameLibrary(other, to: "Third"); #expect(c.workspace.presentations(in: renamed).count == 2); #expect(c.documents.current?.url.path.contains("/Third/") == true); #expect(c.workspace.libraries.map(\.name).contains("Third"))
    }
    @Test func externalFoldersAreOnlyLinked() throws {
        let folder = FileManager.default.temporaryDirectory.appendingPathComponent("amvon-ext-\(UUID())"); try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        try song("Outside", [("V", ["a"])]).encoded().write(to: folder.appendingPathComponent("Outside.pro"))
        files.addExternal(folder); files.addExternal(folder); #expect(c.workspace.libraries.filter(\.isExternal).count == 1)
        let l = c.workspace.libraries.first(where: \.isExternal)!; #expect(c.workspace.presentations(in: l).count == 1)
        files.removeExternal(l); #expect(c.workspace.libraries.allSatisfy { !$0.isExternal }); #expect(FileManager.default.fileExists(atPath: folder.appendingPathComponent("Outside.pro").path))
    }
    @Test func dropsTakeTheWholeSelectionAndLeaveOutsideFilesAlone() throws {
        let other = try files.createLibrary("Second"), made = try ["A", "B", "C"].map { try files.create($0, in: main, size: ProSize(1920, 1080)).url }; lib.refresh(); lib.source = .library(main.url)
        lib.picked = Set(lib.presentations.prefix(2).map(\.path)); #expect(lib.dropped([made[1]]).map(\.lastPathComponent) == ["A.pro", "B.pro"]); #expect(lib.dropped([made[2]]) == [made[2]])
        lib.bring(lib.dropped([made[0]]), to: other); #expect(c.workspace.presentations(in: other).count == 2); #expect(lib.presentations.map(\.lastPathComponent) == ["C.pro"])
        let outside = FileManager.default.temporaryDirectory.appendingPathComponent("amvon-\(UUID())"); try FileManager.default.createDirectory(at: outside, withIntermediateDirectories: true)
        let f = outside.appendingPathComponent("C.pro"); try song("C", [("V", ["a"])]).encoded().write(to: f); lib.bring([f, URL(fileURLWithPath: "/x.txt")], to: main)
        #expect(FileManager.default.fileExists(atPath: f.path)); #expect(lib.presentations.map(\.lastPathComponent).sorted() == ["C 2.pro", "C.pro"])
    }
    @Test func trashAsksFirstAndKeepsTheFile() async throws {
        let d = try open(song("amvon test \(UUID())", [("V", ["a"])]), in: c); d.edit("Unsaved") { $0.name = "Last words" }
        lib.trash([d.url]); #expect(FileManager.default.fileExists(atPath: d.url.path)); #expect(await wait { model.sheet != nil })
        let gone = try files.trash([d.url]); #expect(!FileManager.default.fileExists(atPath: d.url.path)); #expect(c.documents.current == nil)
        let there = try #require(gone.first); defer { try? FileManager.default.removeItem(at: there) }
        #expect(try ProPresentation(data: Data(contentsOf: there)).name == "Last words"); await settle(1.2); #expect(!FileManager.default.fileExists(atPath: d.url.path)) // not written again
    }
    @Test func filesAddedByOthersAppear() async throws {
        #expect(lib.presentations.isEmpty); await settle(0.5)
        try song("Arrived", [("V", ["fresh words"])]).encoded().write(to: main.url.appendingPathComponent("Arrived.pro"))
        #expect(await wait { lib.presentations.count == 1 }); lib.query = "fresh"; #expect(await wait { lib.hits.count == 1 })
    }
    /// The filter at the foot of the list looks at names in one library only.
    @Test func filterNarrowsOneLibraryByName() async throws {
        _ = try files.createLibrary("Second"); await settle(); let other = try #require(lib.libraries.last), main = lib.libraries[0]
        for n in ["Morning river", "River of light", "Ночь", "Лёгкий шаг"] { _ = try files.create(n, in: main, size: ProSize(1920, 1080)) }
        _ = try files.create("River elsewhere", in: other, size: ProSize(1920, 1080)); lib.refresh(); lib.source = .library(main.url)
        func names() -> [String] { lib.visible.map { $0.deletingPathExtension().lastPathComponent } }
        #expect(names().count == 4); lib.filter = "RIVER"; #expect(names() == ["Morning river", "River of light"])
        lib.filter = "light riv"; #expect(names() == ["River of light"]); lib.filter = "легк"; #expect(names() == ["Лёгкий шаг"]); lib.filter = " ."; #expect(names().count == 4)
        // A row that goes out of sight is no longer selected, so nothing unseen is deleted with the rest.
        lib.filter = ""; lib.picked = Set(lib.presentations.map(\.path)); lib.filter = "river"; #expect(lib.picked == Set(lib.visible.map(\.path))); #expect(lib.dropped([lib.visible[0]]).count == 2)
        // New presentations are always seen, and another library starts without a filter.
        lib.create("Fresh", in: main, size: ProSize(1920, 1080)); #expect(lib.filter.isEmpty); #expect(names().contains("Fresh"))
        lib.filter = "river"; lib.create("New river", in: main, size: ProSize(1920, 1080)); #expect(lib.filter == "river"); #expect(names().count == 3)
        lib.source = .library(other.url); #expect(lib.filter.isEmpty); #expect(names() == ["River elsewhere"])
    }
    @Test func openPresentationTakesOutsideChanges() async throws {
        let d = try open(song("S", [("V", ["a"])]), in: c); var other = d.content; other.cues[0].isEnabled = false; await settle(1.1); try other.encoded().write(to: d.url)
        #expect(await wait { d.content.cues[0].isEnabled == false }); #expect(d.lastError == nil)
    }
}

@MainActor @Suite struct Playlists {
    let c = temporaryContext(), model: ShowModel, one: PresentationDocument, two: PresentationDocument, list: UUID
    var lib: LibraryModel { model.library }
    var items: [PlaylistItem] { lib.playlist(list)!.items }
    var live: String? { c.live.slide?.slide.elements.first.map(RichText.plain) }
    init() throws {
        model = ShowModel(c); let l = model.library
        one = try open(song("One", [("V", ["a", "b"])]), in: c)
        var p = song("Two", [("V", ["c"]), ("C", ["d"])]); p.addArrangement("Back", groupIDs: [p.groups[1].id, p.groups[0].id]); two = try open(p, in: c)
        list = l.addPlaylist("Plan").id
        l.insert([PlaylistItem(name: "Start", content: .header(.white)), l.entry(one.url)!, PlaylistItem(name: "Later", content: .placeholder),
                  PlaylistItem(name: "Two", content: .presentation(path: two.url.path, arrangement: p.arrangements[0].id)), PlaylistItem(name: "Two", content: .presentation(path: two.url.path, arrangement: nil))], in: list)
    }
    @Test func goesOnToTheNextEntryAndBack() {
        lib.open(items[1], in: list); model.step(1); #expect(live == "a"); model.step(1); #expect(live == "b")
        model.step(1); #expect(live == "d"); #expect(c.documents.current === two); #expect(lib.runner.open?.item == items[3].id)
        model.step(1); #expect(live == "c"); model.step(1); #expect(live == "c"); #expect(lib.runner.open?.item == items[4].id) // the same file again, in its own order
        model.step(1); #expect(live == "d"); model.step(1); #expect(live == "d")                                              // the end of the plan
        model.step(-1); #expect(live == "c"); model.step(-1); #expect(live == "c"); #expect(lib.runner.open?.item == items[3].id)
        model.step(-1); model.step(-1); #expect(live == "b")
    }
    @Test func staysWhenSwitchedOffOrOpenedByItself() {
        lib.open(one.url); model.step(1); model.step(1); model.step(1); #expect(live == "b")
        model.options.continuesPlaylist = false; lib.open(items[1], in: list); model.show(model.entries[1]); model.step(1); #expect(live == "b")
    }
    /// A plan of a song, an announcement and a song: Space, and “next” from a remote, go through all of it.
    @Test(arguments: [false, true]) func announcementsInThePlan(remote: Bool) throws {
        let news = try open(song("News", [("V", ["n", "m"])]), in: c); lib.setAnnouncement(true, [news.url]); lib.insert([news.url], in: list, before: items[2].id)
        var announced: String? { c.live.announcement?.slide.elements.first.map(RichText.plain) }
        func go(_ d: Int) { if remote { c.commands.run(d > 0 ? .nextSlide : .previousSlide) } else { model.step(d) } }
        lib.open(items[1], in: list); model.step(1); go(1); #expect(live == "b"); #expect(announced == nil)
        go(1); #expect(announced == "n"); #expect(live == "b"); #expect(lib.runner.announced?.item == items[2].id); #expect(lib.runner.shown?.item == items[1].id)
        go(1); #expect(announced == "m"); go(-1); #expect(announced == "n"); go(1)
        go(1); #expect(live == "d"); #expect(announced == nil); #expect(lib.runner.shown?.item == items[4].id) // it makes room for the next song
        go(-1); #expect(announced == "m"); go(-1); go(-1); #expect(live == "b"); #expect(announced == nil)
    }
    @Test func anAnnouncementByItselfDoesNotMoveThePlan() throws {
        let news = try open(song("News", [("V", ["n"])]), in: c); lib.setAnnouncement(true, [news.url]); lib.insert([news.url], in: list, before: nil)
        lib.open(items[1], in: list); model.show(model.entries[1]); #expect(live == "b")
        lib.open(items[5], in: list); model.step(1); #expect(c.live.announcement != nil); #expect(lib.runner.shown?.item == items[1].id)
        lib.open(items[1], in: list); model.step(1); #expect(live == "d"); #expect(c.live.announcement != nil) // the song goes on to its own neighbour
    }
    @Test func mediaBetweenPresentations() throws {
        let url = try Sample.gradient(c.workspace.mediaURL.appendingPathComponent("m.png")); lib.insert([url], in: list, before: items[2].id)
        lib.open(items[1], in: list); model.show(model.entries[1]); model.step(1)
        #expect(c.live.media?.item.path == url.path); #expect(c.live.media?.item.isForeground == true); #expect(c.live.slide == nil); #expect(lib.runner.isBetweenPresentations)
        model.step(1); #expect(live == "d"); #expect(!lib.runner.isBetweenPresentations)
        lib.open(items[2], in: list); model.step(-1); #expect(live == "b")
    }
    /// ⌘Z takes back what was changed in a plan, and nothing else.
    @Test func changesOfAPlanCanBeUndone() async {
        let ids = items.map(\.id), undo = c.undo.lists; await settle()
        func step(_ name: String, _ f: () -> Void) async { await settle(); let before = lib.playlists; f(); #expect(lib.playlists != before); #expect(undo.undoActionName == name); undo.undo(); #expect(lib.playlists == before, "\(name)") }
        await step("Remove entries") { lib.removeItems([ids[1], ids[2]], in: list) }
        await step("Move entry") { lib.moveItems([ids[0]], in: list, before: nil) }
        await step("Add entry") { lib.insert([one.url], in: list, before: ids[0]) }
        await step("Change colour") { lib.setColor(.black, of: items[0], in: list) }
        await step("Duplicate playlist") { lib.duplicatePlaylist(lib.playlist(list)!) }
        await step("Move playlist") { lib.movePlaylist(list, toFolder: "June") }
        lib.movePlaylist(list, toFolder: "June"); await step("Rename folder") { lib.renameFolder("June", to: "July") }; await step("Remove folder") { lib.renameFolder("June", to: nil) }
        // The arrangement of the open entry comes back too.
        await settle(); lib.open(items[3], in: list); let words = two.content.words(two.arrangement); model.useArrangement(nil); #expect(two.content.words(two.arrangement) != words)
        await settle(); undo.undo(); await settle(); #expect(two.content.words(two.arrangement) == words)
    }
    @Test func dropsGoIntoTheGapUnderThePointer() async {
        let ids = items.map(\.id), other = lib.addPlaylist("Other").id, third = lib.addPlaylist("Third").id
        func names() -> [String] { lib.playlists.map(\.name) }
        #expect(DropMark(.before, "x") == .before("x")); #expect(DropMark(.after, "x") == .after("x")); #expect(DropMark(.inside, "x") == .onto("x"))
        lib.movePlaylist(list, to: .after(third.uuidString), folder: nil); #expect(names() == ["Other", "Third", "Plan"]); lib.movePlaylist(third, to: .before(other.uuidString), folder: "June"); #expect(names() == ["Third", "Other", "Plan"]); #expect(lib.folders == ["June"])
        lib.movePlaylist(list, to: .onto("folder June"), folder: "June"); #expect(lib.playlist(list)?.folder == "June")
        #expect(lib.entry(after: ids[4], in: list) == nil); #expect(lib.entry(after: ids[0], in: list) == ids[1])
        await settle(); lib.moveItems([ids[0], ids[2]], from: list, to: other, copying: false); #expect(items.map(\.id) == [ids[1], ids[3], ids[4]]); #expect(lib.playlist(other)?.items.map(\.id) == [ids[0], ids[2]])
        await settle(); lib.moveItems([ids[1]], from: list, to: other, copying: true); #expect(items.count == 3); #expect(lib.playlist(other)?.items.last?.name == "One"); #expect(lib.playlist(other)?.items.last?.id != ids[1])
        c.undo.lists.undo(); c.undo.lists.undo(); #expect(items.map(\.id) == ids); #expect(lib.playlist(other)?.items.isEmpty == true)
    }
    /// The marked row is the one whose slides are open.
    @Test func theOpenRowIsTheMarkedOne() throws {
        lib.source = .playlist(list); lib.open(items[1], in: list); #expect(lib.picked == [items[1].id.uuidString]); model.step(1); model.step(1); model.step(1); #expect(lib.picked == [items[3].id.uuidString])
        lib.source = .library(c.workspace.libraries[0].url); lib.open(two.url)
        func names() -> [String] { lib.picked.map { ($0 as NSString).lastPathComponent } }
        #expect(names() == ["Two.pro"], "\(lib.picked) \(lib.visible)"); lib.duplicate([two.url]); #expect(lib.presentations.count == 3); #expect(names() == ["Two.pro"]); #expect(model.document === two)
        lib.source = .playlist(list); lib.open(one.url); #expect(lib.picked.isEmpty)
    }
    @Test func movedFilesStillPlay() throws {
        let other = try lib.files.createLibrary("Second"); try FileManager.default.moveItem(at: two.url, to: other.url.appendingPathComponent("Two.pro"))
        lib.open(items[1], in: list); model.show(model.entries[1]); model.step(1); #expect(live == "d"); #expect(model.document?.url.path.contains("/Second/") == true)
        #expect(c.commands.run(.slide(presentation: two.url.path, cue: two.content.id("c")))); #expect(live == "c") // macros and timelines name the old place too
        try FileManager.default.removeItem(at: other.url.appendingPathComponent("Two.pro")); lib.open(items[3], in: list); #expect(c.ui.notices.current?.text.contains("“Two” was not found") == true)
    }
    @Test func theChosenListAndFoldersAreRemembered() {
        lib.source = .playlist(list); lib.closedFolders = ["June"]; model.store.save(); let next = ShowModel(c); #expect(next.library.currentPlaylist?.id == list); #expect(next.library.closedFolders == ["June"])
        c.workspace.playlists.items = []; #expect(ShowModel(c).library.library == c.workspace.libraries[0])
    }
    @Test func editingThePlan() {
        let ids = items.map(\.id)
        lib.moveItems([ids[0], ids[3]], in: list, before: ids[2]); #expect(items.map(\.id) == [ids[1], ids[0], ids[3], ids[2], ids[4]])
        #expect(lib.insert([one.url], in: list, before: ids[2], filling: true)); #expect(items[3].id == ids[2]); #expect(items[3].name == "One"); #expect(items.count == 5)
        #expect(!lib.insert([URL(fileURLWithPath: "/a.txt")], in: list)); lib.removeItems([ids[0], ids[4]], in: list); #expect(items.count == 3)
        lib.duplicatePlaylist(lib.playlist(list)!); #expect(lib.playlists.count == 2); #expect(Set(lib.playlists.flatMap(\.items).map(\.id)).count == 6)
    }
    @Test func arrangementChosenInAPlanStaysInThePlan() {
        lib.open(items[4], in: list); model.useArrangement(two.content.arrangements[0].id); #expect(two.content.selectedArrangementID == nil); #expect(two.content.words(two.arrangement) == ["d", "c"])
        #expect(items[4].content == .presentation(path: two.url.path, arrangement: two.content.arrangements[0].id))
        lib.open(two.url); #expect(two.arrangement == nil); model.useArrangement(two.content.arrangements[0].id); #expect(two.content.selectedArrangementID == two.content.arrangements[0].id)
        model.useArrangement(nil); #expect(two.content.selectedArrangementID == nil)
    }
    @Test func foldersAndOrder() {
        let b = lib.addPlaylist("B").id, x = lib.addPlaylist("X", folder: "F").id
        #expect(lib.folders == ["F"]); lib.movePlaylist(b, to: .before(x.uuidString), folder: "F"); #expect(lib.playlists.filter { $0.folder == "F" }.map(\.id) == [b, x])
        lib.movePlaylist(x, to: .before(list.uuidString), folder: nil); #expect(lib.playlists.map(\.id) == [x, list, b]); lib.renameFolder("F", to: nil); #expect(lib.folders.isEmpty)
    }
    @Test func savedWithTheWorkspace() throws {
        c.workspace.playlists.save(); let again = Workspace(root: c.workspace.root); #expect(again.playlists.items == c.workspace.playlists.items)
        model.options.size = 300; model.store.save(); #expect(ShowModel(AppContext(workspace: again)).options.size == 300)
    }
    @Test func pickingRows() {
        #expect(lib.pick("b", in: ["a", "b", "c", "d"], [])); #expect(!lib.pick("d", in: ["a", "b", "c", "d"], .shift)); #expect(lib.picked == ["b", "c", "d"]); #expect(!lib.pick("c", in: ["a", "b", "c", "d"], .command)); #expect(lib.picked == ["b", "d"])
    }
}

@MainActor @Suite struct Searching {
    let c = temporaryContext(), index = SearchIndex()
    func fill() async throws -> [URL] {
        let l = c.workspace.libraries[0].url
        let all = [song("Morning river", [("Verse", ["Light is walking\non the stones", "Every window"])]), song("Harbour", [("Verse", ["Ships in the morning light"])]), song("Утренний свет", [("Verse", ["Тихий свет, ещё один день"])]), song("Լույս", [("Verse", ["Առավոտ լուսո"])]), song("Café", [("V", ["Don’t stop"])])]
        for p in all { try p.encoded().write(to: l.appendingPathComponent(p.name + ".pro")) }
        let urls = c.workspace.presentations(in: c.workspace.libraries[0]); await index.update(urls); return urls
    }
    @Test func findsNamesAndWordsInAnyScript() async throws {
        _ = try await fill()
        func names(_ q: String) async -> [String] { await index.search(q).map(\.name) }
        #expect(await names("morning") == ["Morning river", "Harbour"]); #expect(await names("walking stones") == ["Morning river"]); #expect(await names("еще ОДИН") == ["Утренний свет"])
        #expect(await names("առավոտ") == ["Լույս"]); #expect(await names("cafe") == ["Café"]); #expect(await names("dont stop") == ["Café"]); #expect(await names("light window") == ["Morning river"]); #expect(await names("nothing here").isEmpty); #expect(await names(" ,").isEmpty)
        let h = await index.search("on the stones").first; #expect(h?.slide == 1); #expect(h?.snippet == "on the stones"); #expect(h?.cueID != nil)
    }
    @Test func followsChangedAndDeletedFiles() async throws {
        var urls = try await fill(); let u = urls.first { $0.lastPathComponent == "Harbour.pro" }!
        try song("Harbour", [("V", ["Completely new sentence"])]).encoded().write(to: u); await index.update(c.workspace.presentations(in: c.workspace.libraries[0]))
        #expect(await index.search("ships").isEmpty); #expect(await index.search("new sentence").count == 1)
        urls.removeAll { $0 == u }; await index.update(urls); #expect(await index.search("sentence").isEmpty); #expect(await index.count == 4)
    }
    @Test func hitsOpenTheRightSlide() async throws {
        _ = try await fill(); c.workspace.reloadLibraries(); let model = ShowModel(c); model.library.query = "every window"
        #expect(await wait { model.library.hits.count == 1 }); model.library.open(model.library.hits[0])
        #expect(model.document?.url.lastPathComponent == "Morning river.pro"); #expect(model.selection == [model.entries[1].id])
    }
}

/// Context menus as AppKit would open them.
@MainActor func contextMenu<V: View>(@ViewBuilder _ content: @escaping () -> V) throws -> [String: NSMenuItem] {
    let view = NSHostingView(rootView: Color.black.frame(width: 100, height: 100).contentShape(.rect).contextMenu(menuItems: content))
    let w = NSWindow(contentRect: CGRect(x: 0, y: 0, width: 100, height: 100), styleMask: [.borderless], backing: .buffered, defer: false); w.isReleasedWhenClosed = false; w.contentView = view; view.layoutSubtreeIfNeeded()
    let click = try #require(NSEvent.mouseEvent(with: .rightMouseDown, location: CGPoint(x: 50, y: 50), modifierFlags: [], timestamp: 0, windowNumber: w.windowNumber, context: nil, eventNumber: 0, clickCount: 1, pressure: 1))
    let m = try #require(view.hitTest(CGPoint(x: 50, y: 50))?.menu(for: click) ?? view.menu(for: click)); m.delegate?.menuNeedsUpdate?(m); m.update()
    return Dictionary(m.items.map { ($0.title, $0) }, uniquingKeysWith: { a, _ in a })
}
@MainActor func choose(_ i: NSMenuItem?) throws { let i = try #require(i); #expect(NSApp.sendAction(try #require(i.action), to: i.target, from: i)) }

@MainActor @Suite struct ContextMenus {
    let c = temporaryContext(), model: ShowModel, one: PresentationDocument, two: PresentationDocument
    /// Menus are let go after the test, and still look at their model then.
    private static var kept: [ShowModel] = []
    init() throws { model = ShowModel(c); Self.kept.append(model); one = try open(song("One", [("V", ["a", "b"])]), in: c); two = try open(song("Two", [("V", ["c"])]), in: c) }

    @Test func aFileInTheListBecomesAnAnnouncement() throws {
        let u = one.url; func menu(_ l: [URL]) throws -> [String: NSMenuItem] { let lib = model.library; return try contextMenu { PresentationMenu(library: lib, urls: l) } }
        var m = try menu([u]); #expect(m["Main slides"]?.state == .on && m["Announcements"]?.state == .off)
        try choose(m["Announcements"]); #expect(one.content.isAnnouncement); #expect(try ProPresentation(data: Data(contentsOf: u)).isAnnouncement)
        m = try menu([u]); #expect(m["Main slides"]?.state == .off && m["Announcements"]?.state == .on)
        m = try menu([u, two.url]); #expect(m["Main slides"]?.state == .off && m["Announcements"]?.state == .off, "some are, some are not")
        try choose(m["Main slides"]); #expect(!one.content.isAnnouncement && !two.content.isAnnouncement)
    }
    @Test func mediaOnASlide() throws {
        model.attach([MediaItem(name: "v", path: "/nowhere/v.mov", kind: .video)], to: model.entries[0].id); model.rebuild(); let show = model, id = model.entries[0].id
        let video = try #require(try contextMenu { SlideMenu(model: show, id: id) }["Video"]?.submenu); video.delegate?.menuNeedsUpdate?(video); video.update()
        let m = Dictionary(video.items.map { ($0.title, $0) }, uniquingKeysWith: { a, _ in a })
        #expect(m["Loop endlessly"]?.state == .on && m["Play the next one"] == nil); try choose(m["Stretch to fill"]); try choose(m["Play once and hold"])
        let now = try #require(two.content.cues[0].actions.compactMap(\.mediaItem).first); #expect(now.scaling == .stretch && MediaEnd(now) == .hold)
    }
}
