import Foundation
import Testing
@testable import Core

@MainActor @Suite struct MediaFilesTests {
    let fm = FileManager.default, c = temporaryContext()
    func file(_ path: String, _ d: Data) throws -> URL { let u = c.workspace.root.appendingPathComponent(path); try fm.createDirectory(at: u.deletingLastPathComponent(), withIntermediateDirectories: true); try d.write(to: u); return u.standardizedFileURL }
    func stored() throws -> [String] { try fm.contentsOfDirectory(atPath: c.workspace.mediaURL.path).sorted() }

    @Test func linksToTheOriginal() throws {
        defer { try? fm.removeItem(at: c.workspace.root) }
        let u = try file("elsewhere/loop.mp4", Data([1]))
        #expect(try c.workspace.home(for: u) == u); #expect(try stored() == [])
    }
    @Test func copiesOnlyWhatWouldDisappearOrWasAskedFor() throws {
        defer { try? fm.removeItem(at: c.workspace.root) }
        let shot = try file("TemporaryItems/NSIRD_x/shot.png", Data([1])), pasted = try file("tmp/pasted.png", Data([2])), one = try file("one/logo.png", Data([3])), two = try file("two/logo.png", Data([4]))
        let media = c.workspace.mediaURL.standardizedFileURL.path + "/"
        #expect(try c.workspace.home(for: shot).path.hasPrefix(media)); #expect(try c.workspace.home(for: pasted, passing: true).path.hasPrefix(media))
        c.workspace.copiesMedia = true
        #expect(try c.workspace.home(for: one).lastPathComponent == "logo.png"); #expect(try c.workspace.home(for: one).lastPathComponent == "logo.png")
        let second = try c.workspace.home(for: two); #expect(second.lastPathComponent == "logo 2.png"); #expect(try c.workspace.home(for: second) == second.standardizedFileURL)
        #expect(try stored() == ["logo 2.png", "logo.png", "pasted.png", "shot.png"])
        c.workspace.mediaRules.save(); #expect(Workspace(root: c.workspace.root).copiesMedia)
    }
}
