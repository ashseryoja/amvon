import Foundation
import Testing
@testable import Core

@MainActor @Suite struct FindingTests {
    @Test func wordsInAnyOrderWithoutAccents() {
        #expect("Лёгкий шаг".matches("шаг легк")); #expect("Café – River’s end".matches("rivers CAFE")); #expect(!"River".matches("river x"))
        #expect("Anything".matches(" . ")); #expect(SearchText(" . ").isEmpty); #expect(SearchText.fold("  A—b,  C ") == "a b c")
    }
    @Test func movedFilesAreFound() throws {
        let c = temporaryContext(), fm = FileManager.default; defer { try? fm.removeItem(at: c.workspace.root) }
        func put(_ u: URL) throws -> URL { try fm.createDirectory(at: u.deletingLastPathComponent(), withIntermediateDirectories: true); try Data([1]).write(to: u); return u }
        let other = c.workspace.librariesURL.appendingPathComponent("Second"), song = try put(other.appendingPathComponent("S.pro")); c.workspace.reloadLibraries()
        let old = c.workspace.libraries[0].url.appendingPathComponent("S.pro").path, entry = PlaylistItem(name: "S", content: .presentation(path: old, arrangement: nil))
        #expect(c.locate(entry)?.standardizedFileURL == song.standardizedFileURL); #expect(c.locate(presentation: "/x/T.pro") == nil); #expect(c.locate(PlaylistItem(name: "H", content: .placeholder)) == nil)
        #expect(!c.commands.run(.slide(presentation: "/x/T.pro", cue: "a")))
        // Media: the folder of the workspace, then the place the bin was pointed at.
        let clip = try put(c.workspace.mediaURL.appendingPathComponent("a.mp4")), far = try put(c.workspace.root.appendingPathComponent("new place/b.mp4"))
        #expect(c.locate(media: "/old/a.mp4")?.standardizedFileURL == clip.standardizedFileURL); #expect(c.locate(media: "/old/b.mp4") == nil)
        var bin = MediaPlaylist(name: "Bin"); bin.items = [MediaItem(name: "b", path: far.path, kind: .video)]; c.workspace.media.items = [bin]
        #expect(c.locate(media: "/old/b.mp4") == far)
    }
}
