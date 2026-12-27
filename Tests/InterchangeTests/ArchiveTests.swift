import Foundation
import Testing
@testable import Interchange

/// Changes bytes of an archive in place, to imitate damage and attacks.
func patched(_ d: Data, _ find: String, _ with: String) -> Data {
    precondition(find.utf8.count == with.utf8.count)
    var d = d
    while let r = d.range(of: Data(find.utf8)) { d.replaceSubrange(r, with: Data(with.utf8)) }
    return d
}
func zipped(_ s: Scratch, _ files: [(String, Data)], _ name: String = "\(UUID()).zip") throws -> URL {
    let u = s(name), z = try ZipWriter(u)
    for f in files { try z.add(f.1, as: f.0) }
    try z.finish()
    return u
}
/// The offset of the first central directory record.
func directory(_ d: Data) -> Int { d.range(of: Data([0x50, 0x4b, 1, 2]))!.lowerBound }

@Suite struct Archives {
    @Test func whatIsWrittenIsReadBack() throws {
        let s = try Scratch()
        let long = Data((0..<3_000_000).map { UInt8(truncatingIfNeeded: $0 / 7) }), file = try s.write("source.bin", Data((0..<70_000).map { _ in UInt8.random(in: 0...255) }))
        let u = s("a.zip"), z = try ZipWriter(u)
        try z.add(Data("hello".utf8), as: "Папка/Текст.txt"); try z.add(long, as: "long.bin"); try z.add(file: file, as: "Media/photo.jpg"); try z.add(Data(), as: "empty")
        #expect(!FileManager.default.fileExists(atPath: u.path)) // appears only when it is complete
        try z.finish()
        let r = try ZipReader(url: u)
        try r.checkPaths()
        #expect(r.entries.map(\.name) == ["Папка/Текст.txt", "long.bin", "Media/photo.jpg", "empty"])
        #expect(try r.data("Папка/Текст.txt") == Data("hello".utf8)); #expect(try r.data("long.bin") == long); #expect(try r.data("empty").isEmpty)
        try r.extract(#require(r.entry("Media/photo.jpg")), to: s("out/photo.jpg"))
        #expect(try Data(contentsOf: s("out/photo.jpg")) == Data(contentsOf: file))
        #expect(throws: ArchiveError.missing("nothing")) { try r.data("nothing") }
    }
    @Test func otherProgramsCanReadOurArchives() throws {
        let s = try Scratch(), u = try zipped(s, [("one.txt", Data("1".utf8)), ("dir/два.txt", Data(repeating: 65, count: 100_000))])
        let p = Process(); p.executableURL = URL(fileURLWithPath: "/usr/bin/unzip"); p.arguments = ["-tq", u.path]; p.standardOutput = Pipe()
        try p.run(); p.waitUntilExit()
        #expect(p.terminationStatus == 0)
    }
    @Test func archivesOfTheSystemAreRead() throws {
        let s = try Scratch(); try s.write("in/one.txt", "first"); try s.write("in/sub/two.txt", String(repeating: "second ", count: 5000))
        let p = Process(); p.executableURL = URL(fileURLWithPath: "/usr/bin/zip"); p.arguments = ["-qr", s("x.zip").path, "."]; p.currentDirectoryURL = s("in")
        try p.run(); p.waitUntilExit()
        let r = try ZipReader(url: s("x.zip"))
        #expect(try r.data("sub/two.txt").count == 35_000); #expect(try r.data("one.txt") == Data("first".utf8))
    }
    @Test(arguments: ["../../evil.txt", "/etc/evil1.txt", "a/../../ev.txt", "..\\..\\evil.txt", "C:\\win\\ev.txt"]) func pathsThatLeaveTheFolderAreRefused(_ bad: String) throws {
        let s = try Scratch(), good = String(repeating: "a", count: bad.utf8.count), u = try zipped(s, [("ok.txt", Data("x".utf8)), (good, Data("y".utf8))])
        let r = try ZipReader(data: patched(Data(contentsOf: u), good, bad))
        #expect(throws: ArchiveError.unsafePath(bad)) { try r.checkPaths() }
    }
    @Test func linksAreRefused() throws {
        let s = try Scratch(); var d = try Data(contentsOf: zipped(s, [("link", Data("/etc/passwd".utf8))])); let c = directory(d)
        d[c + 5] = 3; d[c + 40] = 0xFF; d[c + 41] = 0xA1 // made on Unix, mode of a symbolic link
        #expect(try ZipReader(data: d).entries[0].isLink)
        #expect(throws: ArchiveError.unsafePath("link")) { try ZipReader(data: d).checkPaths() }
    }
    @Test func bombsAreRefused() throws {
        let s = try Scratch(), zeros = Data(count: 40 << 20)
        let real = try Data(contentsOf: zipped(s, [("zeros", zeros)]))
        #expect(real.count < 200_000)
        #expect(throws: ArchiveError.tooLarge("zeros")) { try ZipReader(data: real) }
        // The same file claiming to be small.
        var lie = real; let c = directory(lie)
        lie.replaceSubrange(c + 24..<c + 28, with: [0, 16, 0, 0])
        let r = try ZipReader(data: lie)
        #expect(throws: ArchiveError.tooLarge("zeros")) { try r.data("zeros") }
        #expect(throws: ArchiveError.tooLarge("zeros")) { try r.extract(r.entries[0], to: s("zeros")) }
        #expect(try FileManager.default.contentsOfDirectory(atPath: s.url.path).allSatisfy { $0.hasSuffix(".zip") }) // nothing left behind
        var few = ZipReader.Limits(); few.entries = 2
        let many = try Data(contentsOf: zipped(s, (0..<3).map { ("\($0)", Data("x".utf8)) }))
        #expect(throws: ArchiveError.self) { try ZipReader(data: many, limits: few) }
    }
    @Test func damageIsNoticed() throws {
        let s = try Scratch(), text = Data((0..<20_000).map { UInt8(truncatingIfNeeded: $0 &* 31 / 5) }), good = try Data(contentsOf: zipped(s, [("text", text)]))
        #expect(throws: ArchiveError.notAnArchive) { try ZipReader(data: Data("not a zip".utf8)) }
        #expect(throws: ArchiveError.notAnArchive) { try ZipReader(data: Data()) }
        #expect(throws: ArchiveError.self) { try ZipReader(data: good.prefix(good.count / 2)) }
        var crc = good; crc[directory(crc) + 16] ^= 1
        #expect(throws: ArchiveError.damaged("text")) { try ZipReader(data: crc).data("text") }
        var flip = good; for i in 200..<240 { flip[i] ^= 0xFF }
        #expect(throws: ArchiveError.self) { try ZipReader(data: flip).data("text") }
        var locked = good; locked[directory(locked) + 8] |= 1
        #expect(throws: ArchiveError.encrypted("text")) { try ZipReader(data: locked).data("text") }
    }
    /// Whatever the bytes are, the answer is an error, never a crash.
    @Test func randomDamageNeverCrashes() throws {
        let s = try Scratch(), good = try Data(contentsOf: zipped(s, [("a", Data(repeating: 7, count: 3000)), ("b/c", Data("hello".utf8))]))
        var g = SystemRandomNumberGenerator()
        for _ in 0..<1500 {
            var d = good
            for _ in 0..<Int.random(in: 1...6, using: &g) { d[Int.random(in: 0..<d.count, using: &g)] = UInt8.random(in: 0...255, using: &g) }
            if Bool.random(using: &g) { d = d.prefix(Int.random(in: 0...d.count, using: &g)) }
            if let r = try? ZipReader(data: Data(d)) { for e in r.entries { _ = try? r.data(e) } }
        }
    }
}

@Suite struct TextAndXML {
    @Test func entitiesAreRefused() {
        let bomb = "<?xml version=\"1.0\"?><!DOCTYPE a [<!ENTITY x \"ha\"><!ENTITY y \"&x;&x;\">]><a>&y;</a>"
        #expect(throws: XMLStream.Failure.customEntities) { try XMLNode.parse(Data(bomb.utf8)) }
        #expect(throws: XMLStream.Failure.customEntities) { try XMLNode.parse(bomb.data(using: .utf16)!) }
        #expect(throws: XMLStream.Failure.damaged) { try XMLNode.parse(Data("<a><b></a>".utf8)) }
        #expect(throws: XMLStream.Failure.self) { try XMLNode.parse(Data()) }
    }
    @Test func nodesAreFound() throws {
        let n = try XMLNode.parse(Data("<w:a xmlns:w='u' w:k='1'><w:b>one &amp; two</w:b><c r:id='7'><b>x</b></c></w:a>".utf8))
        #expect(n.name == "a" && n["k"] == "1"); #expect(n.first("b")?.text == "one & two"); #expect(n.at("c", "b")?.text == "x"); #expect(n.first("c")?["r:id"] == "7"); #expect(n.descendants("b").count == 2)
    }
    @Test func encodingsAreRecognised() {
        let s = "Привет, мир. Это проверка кодировки текста.\nВторая строка"
        #expect(TextFile.decode(Data(s.utf8)) == s); #expect(TextFile.decode(Data([0xEF, 0xBB, 0xBF]) + Data(s.utf8)) == s)
        #expect(TextFile.decode(s.data(using: .utf16)!) == s); #expect(TextFile.decode(s.data(using: .windowsCP1251)!) == s)
        #expect(TextFile.decode(Data()) == "")
    }
}
