import Foundation
import Testing
@testable import ProFormat

let samples = URL(fileURLWithPath: #filePath).deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("samples")

@Test(arguments: ["test-ours.pro", "test-after-propresenter.pro"]) func sampleIsLossless(_ name: String) throws {
    let data = try Data(contentsOf: samples.appendingPathComponent(name))
    let p = try ProPresentation(data: data)
    #expect(p.encoded() == data)
    #expect(p.sequence().count == 9)
    #expect(p.sequence().first?.group.name == "Verse 1")
}
@Test func editTouchesOnlyItsField() throws {
    var m = WireMessage([.init(1, .varint(7)), .init(99, .bytes(Data([1, 2, 3]))), .init(3, .fixed32(5))])
    m.set(2, string: "x")
    m.edit([4, 1]) { $0.set(2, double: 1.5) }
    let r = try WireMessage(data: m.encoded())
    #expect(r.fields.map(\.number) == [1, 2, 4, 99, 3] || r.fields.map(\.number) == [1, 2, 99, 3, 4])
    #expect(r.data(99) == Data([1, 2, 3])); #expect(r.at(4, 1)?.double(2) == 1.5)
}
@Test func damagedInputThrows() {
    #expect(throws: WireError.self) { try WireMessage(data: Data([0x0A, 0x05, 1])) }
    #expect(throws: WireError.self) { try WireMessage(data: Data([0xFF])) }
    #expect(throws: WireError.self) { try WireMessage(data: Data([0x0B])) }
    #expect(throws: WireError.self) { try ProPresentation(data: Data()) }
}
@Test func unknownFieldsSurviveEveryEdit() throws {
    var p = ProPresentation(name: "Test")
    p.raw.set(777, string: "future")
    p.groups[0].raw.set(778, string: "future group")
    var cue = p.cues[0]; cue.raw.set(779, string: "future cue")
    var slide = try #require(cue.slide); slide.raw.edit([1]) { $0.set(780, string: "future slide") }
    slide.elements = [ProElement(name: "Original", frame: ProRect(0, 0, 100, 100), rtf: Data("{\\rtf1 a}".utf8))]
    cue.slide = slide; p.cues[0] = cue
    p.name = "Renamed"; p.groups[0].name = "Chorus"
    let q = try ProPresentation(data: p.encoded())
    #expect(q == p); #expect(q.raw.string(777) == "future"); #expect(q.groups[0].raw.string(778) == "future group")
    #expect(q.cues[0].raw.string(779) == "future cue"); #expect(q.cues[0].slide?.raw.message(1)?.string(780) == "future slide")
}
@Test func arrangementControlsOrder() {
    var p = ProPresentation(name: "A")
    let c = ProCue.blank(size: ProSize(1920, 1080)); var g = ProGroup(name: "Chorus", color: .white); g.cueIDs = [c.id]
    p.cues.append(c); p.groups.append(g)
    let a = ProArrangement(name: "Live", groupIDs: [g.id, p.groups[0].id, g.id]); p.arrangements = [a]
    #expect(p.sequence().map(\.group.name) == ["Verse 1", "Chorus"])
    p.selectedArrangementID = a.id
    #expect(p.sequence().map(\.group.name) == ["Chorus", "Verse 1", "Chorus"])
}
/// Optional read-only check over a real library: AMVON_PRO_FILES=<folder>
@Test(.enabled(if: ProcessInfo.processInfo.environment["AMVON_PRO_FILES"] != nil)) func realLibraryIsLossless() async throws {
    let root = URL(fileURLWithPath: ProcessInfo.processInfo.environment["AMVON_PRO_FILES"]!)
    let files = (FileManager.default.enumerator(at: root, includingPropertiesForKeys: nil)?.compactMap { $0 as? URL } ?? []).filter { $0.pathExtension == "pro" }
    #expect(!files.isEmpty)
    let results = try await withThrowingTaskGroup(of: (Bool, Int, Int).self) { g in
        for f in files { g.addTask {
            let d = try Data(contentsOf: f), p = try ProPresentation(data: d)
            var q = p; q.cues = p.cues.map { var c = $0; c.slide = c.slide; return c } // rewrite every slide through the typed layer
            return (p.encoded() == d && q.encoded() == d, p.cues.count, p.sequence(arrangement: "").count)
        } }
        return try await g.reduce(into: []) { $0.append($1) }
    }
    print("files \(results.count), lossless \(results.filter(\.0).count), cues \(results.map(\.1).reduce(0, +)), shown \(results.map(\.2).reduce(0, +))")
    let damaged = results.filter { !$0.0 }.count; #expect(damaged == 0)
}
