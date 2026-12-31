import Foundation
import Testing
import Core
@testable import Automation

@Suite struct HTTPParsing {
    func parse(_ s: String) throws -> HTTPRequest? { var p = HTTPParser(); p.append(Data(s.utf8)); return try p.next() }
    func status(_ s: String) -> Int? { do { _ = try parse(s); return nil } catch { return (error as? HTTPError)?.status } }

    @Test func readsRequestsPieceByPiece() throws {
        var p = HTTPParser()
        for b in Data("POST /api/v1/command?x=a%20b&y HTTP/1.1\r\nHost: a:1\r\nContent-Length: 4\r\nCookie: q=1; amvon=k\r\n\r\nbo".utf8) { p.append(Data([b])); #expect(try p.next() == nil) }
        p.append(Data("dyGET / HTTP/1.1\r\n\r\n".utf8))
        let r = try #require(try p.next())
        #expect(r.method == "POST"); #expect(r.path == "/api/v1/command"); #expect(r.query == ["x": "a b", "y": ""]); #expect(r.body == Data("body".utf8)); #expect(r.cookies["amvon"] == "k")
        #expect(try p.next()?.path == "/"); #expect(p.isEmpty)
    }
    @Test func encodedSlashDoesNotAddALevel() throws { #expect(try parse("GET /api/v1/..%2F..%2Fetc HTTP/1.1\r\n\r\n")?.segments == ["api", "v1", "../../etc"]) }
    @Test(arguments: ["hello\r\n\r\n", "GET  / HTTP/1.1\r\n\r\n", "get / HTTP/1.1\r\n\r\n", "GET http://x/ HTTP/1.1\r\n\r\n", "GET / HTTP/1.1\r\nBad header\r\n\r\n", "GET / HTTP/1.1\r\nA b: c\r\n\r\n", "GET / HTTP/1.1\r\nHost: a\r\nHost: b\r\n\r\n",
                      "GET / HTTP/1.1\r\nContent-Length: 1\r\nContent-Length: 2\r\n\r\n", "GET / HTTP/1.1\r\nContent-Length: -1\r\n\r\n", "GET / HTTP/1.1\r\nContent-Length: +1\r\n\r\n", "GET / HTTP/1.1\r\nA: b\nC: d\r\n\r\n", "GET / HTTP/1.1\r\n folded: x\r\n\r\n"])
    func refusesAmbiguousRequests(_ s: String) { #expect(status(s) == 400) }
    @Test func hasLimits() {
        #expect(status("GET / HTTP/1.1\r\nA: " + String(repeating: "x", count: 20_000)) == 431)
        #expect(status("GET / HTTP/1.1\r\n" + String(repeating: "A: b\r\n", count: 100) + "\r\n") == 431)
        #expect(status("GET /" + String(repeating: "x", count: 3000) + " HTTP/1.1\r\n\r\n") == 414)
        #expect(status("POST / HTTP/1.1\r\nContent-Length: 70000\r\n\r\n") == 413)
        #expect(status("POST / HTTP/1.1\r\nContent-Length: 99999999999999999999999\r\n\r\n") == 413)
        #expect(status("POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n") == 501)
        #expect(status("GET / HTTP/2.0\r\n\r\n") == 505)
    }
}

@Suite struct WebSocketFrames {
    func masked(_ op: UInt8, _ d: Data, final: Bool = true) -> Data {
        let key: [UInt8] = [7, 8, 9, 10]
        var f = Data([(final ? 0x80 : 0) | op])
        if d.count < 126 { f.append(0x80 | UInt8(d.count)) } else { f.append(0x80 | 126); f.append(contentsOf: [UInt8(d.count >> 8), UInt8(d.count & 255)]) }
        return f + key + d.enumerated().map { $1 ^ key[$0 & 3] }
    }
    func code(_ d: Data) -> UInt16? { var r = WebSocket.Reader(); r.append(d); do { _ = try r.next(); return nil } catch { return (error as? WebSocket.ProtocolError)?.code } }
    @Test func answersTheExampleFromTheStandard() { #expect(WebSocket.accept("dGhlIHNhbXBsZSBub25jZQ==") == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=") }
    @Test func joinsPiecesAroundAPing() throws {
        var r = WebSocket.Reader()
        for b in masked(1, Data("Hel".utf8), final: false) + masked(9, Data("p".utf8)) + masked(0, Data("lo".utf8)) + masked(1, Data(String(repeating: "x", count: 300).utf8)) { r.append(Data([b])) }
        #expect(try r.next() == .ping(Data("p".utf8))); #expect(try r.next() == .text("Hello")); #expect(try r.next() == .text(String(repeating: "x", count: 300))); #expect(try r.next() == nil)
    }
    @Test func refusesBadFrames() {
        #expect(code(Data([0x81, 1, 65])) == 1002) // not masked
        #expect(code(masked(0, Data())) == 1002); #expect(code(masked(2, Data([1]))) == 1003); #expect(code(masked(1, Data([0xff, 0xfe]))) == 1007); #expect(code(masked(9, Data(), final: false)) == 1002)
        #expect(code(Data([0x81, 0xff, 0, 0, 0, 0, 0, 2, 0, 0, 1, 2, 3, 4])) == 1009); #expect(code(Data([0x81, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 1, 2, 3, 4])) == 1009)
    }
}

@Suite struct Access {
    final class Clock: @unchecked Sendable { var date = Date(timeIntervalSince1970: 1_800_000_000) }
    func make(_ c: Clock = Clock()) -> Auth { Auth(AccessRecord(control: StoredSecret("ABCD-2345", isCode: true, iterations: 1000), view: StoredSecret("Only watch", isCode: false, iterations: 1000)), now: { c.date }) }

    @Test func givesTheRightRole() throws {
        let a = make()
        #expect(try a.login(" abcd 2345", name: "Phone", client: "1").get().device.role == .control)
        let v = try a.login("Only watch", name: "Tablet", client: "1").get()
        #expect(v.device.role == .view); #expect(a.device(for: v.key)?.name == "Tablet")
        #expect(a.device(for: v.key + "x") == nil); #expect(a.device(for: "") == nil); #expect(a.device(for: String(repeating: "A", count: 43)) == nil)
        #expect(throws: Auth.LoginError.wrong) { try a.login("only watch", name: "", client: "1").get() }
    }
    @Test func keepsNoSecretOnDisk() throws {
        let a = make(), k = try a.login("ABCD2345", name: "Phone", client: "1").get().key
        let saved = String(data: try JSONEncoder().encode(a.snapshot), encoding: .utf8)!
        #expect(!saved.contains("ABCD")); #expect(!saved.contains(k)); #expect(!saved.contains("Only watch"))
        #expect(StoredSecret("same", isCode: false, iterations: 1000).hash != StoredSecret("same", isCode: false, iterations: 1000).hash)
    }
    @Test func slowsDownGuessing() throws {
        let c = Clock(), a = make(c)
        for _ in 0..<4 { #expect(throws: Auth.LoginError.wrong) { try a.login("x", name: "", client: "bad").get() } }
        #expect(throws: Auth.LoginError.wrong) { try a.login("x", name: "", client: "bad").get() }
        #expect(throws: Auth.LoginError.wait(seconds: 30)) { try a.login("ABCD2345", name: "", client: "bad").get() }
        #expect(throws: Never.self) { try a.login("ABCD2345", name: "", client: "good").get() }
        c.date += 31
        #expect(throws: Auth.LoginError.wrong) { try a.login("x", name: "", client: "bad").get() }
        #expect(throws: Auth.LoginError.wait(seconds: 60)) { try a.login("ABCD2345", name: "", client: "bad").get() }
        c.date += 61
        #expect(throws: Never.self) { try a.login("ABCD2345", name: "", client: "bad").get() }
    }
    @Test func manyAddressesShareOneLimit() {
        let a = make(); var waits = 0
        for i in 0..<80 { if case .failure(.wait) = a.login("x", name: "", client: "\(i)") { waits += 1 } }
        #expect(waits == 20)
    }
    @Test func devicesExpireAndCanBeForgotten() throws {
        let c = Clock(), a = make(c), one = try a.login("ABCD2345", name: "1", client: "1").get(), two = try a.login("ABCD2345", name: "2", client: "1").get()
        a.revoke([one.device.id]); #expect(a.device(for: one.key) == nil); #expect(a.device(for: two.key) != nil)
        c.date += 29 * 86400; #expect(a.device(for: two.key) != nil) // a visit extends it
        c.date += 29 * 86400; #expect(a.device(for: two.key) != nil)
        c.date += 31 * 86400; #expect(a.device(for: two.key) == nil)
    }
    @Test func comparesInFull() { #expect(constantTimeEqual(Data([1, 2]), Data([1, 2]))); #expect(!constantTimeEqual(Data([1, 2]), Data([1, 3]))); #expect(!constantTimeEqual(Data([1]), Data([1, 2]))) }
    @Test func codesAreRandomAndReadable() { let all = Set((0..<200).map { _ in StoredSecret.newCode() }); #expect(all.count == 200); #expect(all.allSatisfy { $0.count == 9 && !$0.contains("O") && !$0.contains("0") && !$0.contains("1") && !$0.contains("I") }) }
}

@Suite struct MIDIParsing {
    @Test func readsMessages() {
        #expect(MIDIMessage([0x92, 60, 100]).map { [$0.channel, $0.number, $0.value] } == [3, 60, 100]); #expect(MIDIMessage([0x92, 60, 100])?.kind == .note)
        #expect(MIDIMessage([0x92, 60, 0])?.kind == .noteOff); #expect(MIDIMessage([0xb0, 7, 64])?.kind == .control); #expect(MIDIMessage([0xcf, 4])?.kind == .program)
        #expect(MIDIMessage([60, 100]) == nil); #expect(MIDIMessage([]) == nil); #expect(MIDIWords.note(60) == "C4")
        #expect(MIDIMessage([0x90, 60, 100])?.title == "note C4 (60), velocity 100, channel 1")
    }
    @Test func splitsTypedBytes() {
        #expect(MIDIMessage.split([0x90, 60, 100, 0xc0, 5, 0xf0, 0x7f, 1, 0xf7, 0xf8]) == [[0x90, 60, 100], [0xc0, 5], [0xf0, 0x7f, 1, 0xf7], [0xf8]])
        for bad in [[60, 100], [0x90, 60], [0x90, 60, 200], [0xf0, 1, 2], []] as [[UInt8]] { #expect(MIDIMessage.split(bad) == nil) }
    }
    @Test(arguments: [[0x90, 60, 100], [0xc3, 9], [0xf1, 0x25], [0xf8], [0xf0, 0x7f, 0x7f, 1, 1, 0x61, 2, 3, 4, 0xf7], [0xf0, 1, 0xf7], [0xf0, 1, 2, 3, 4, 5, 6, 0xf7]] as [[UInt8]])
    func packetsKeepEveryByte(_ b: [UInt8]) { var r = UMP(); #expect(r.messages(UMP.words(b)).map(\.bytes) == [b]) }
    @Test func mappingMatchesWhatItSays() {
        let note = MIDIMessage([0x91, 60, 100])!
        var m = MIDIMapping(channel: nil, kind: .note, number: 60); #expect(m.matches(note, from: "A"))
        m.channel = 1; #expect(!m.matches(note, from: "A")); m.channel = 2; #expect(m.matches(note, from: "A")); m.device = "B"; #expect(!m.matches(note, from: "A")); m.device = "A"; m.isOn = false; #expect(!m.matches(note, from: "A"))
    }
}

@Suite struct OSCParsing {
    @Test func roundTrips() {
        let m = OSCMessage(address: "/amvon/x", values: [.int(-5), .float(1.5), .string("Привет"), .bool(true), .string("four"), .bool(false)])
        #expect(m.encoded().count % 4 == 0); #expect(OSCMessage.parse(m.encoded()) == [m])
        #expect(OSCMessage.parse(Data("/a\0\0".utf8)) == [OSCMessage(address: "/a")])
    }
    @Test func readsBundles() {
        let a = OSCMessage(address: "/a", values: [.int(1)]), b = OSCMessage(address: "/b", values: [.string("x")])
        var d = Data("#bundle\0".utf8) + Data(count: 8)
        for m in [a, b] { let e = m.encoded(); d += Data([0, 0, 0, UInt8(e.count)]) + e }
        #expect(OSCMessage.parse(d) == [a, b]); #expect(OSCMessage.parse(d.dropLast(4)) == nil)
        var deep = a.encoded(); for _ in 0..<8 { deep = Data("#bundle\0".utf8) + Data(count: 8) + Data([0, 0, 0, UInt8(deep.count)]) + deep }
        #expect(OSCMessage.parse(deep) == nil)
    }
    @Test func refusesDamagedPackets() {
        let good = OSCMessage(address: "/abc", values: [.string("text"), .int(7)]).encoded()
        for n in 1..<good.count { _ = OSCMessage.parse(good.prefix(n)) }
        for i in good.indices { var d = good; d[i] ^= 0xff; _ = OSCMessage.parse(d) }
        #expect(OSCMessage.parse(Data()) == nil); #expect(OSCMessage.parse(Data("abc\0".utf8)) == nil); #expect(OSCMessage.parse(Data("/a\0\0,i\0\0".utf8)) == nil); #expect(OSCMessage.parse(Data("/a\0\0,s\0\0abcd".utf8)) == nil); #expect(OSCMessage.parse(Data(count: 9000)) == nil)
    }
    func action(_ a: String, _ v: [OSCMessage.Value] = []) -> NSDictionary? { OSCMessage(address: a, values: v).action() as NSDictionary? }
    @Test func turnsAddressesIntoActions() {
        #expect(action("/amvon/next") == ["action": "next"]); #expect(action("/amvon/next", [.int(1)]) == ["action": "next"]); #expect(action("/amvon/next", [.float(0)]) == nil)
        #expect(action("/amvon/clear") == ["action": "clearAll"]); #expect(action("/amvon/clear/media") == ["action": "clear", "layer": "media"])
        #expect(action("/amvon/macro", [.string("Go")]) == ["action": "macro", "name": "Go"]); #expect(action("/amvon/macro/Go%20now", [.int(1)]) == ["action": "macro", "name": "Go now"])
        #expect(action("/amvon/playlist", [.string("In")]) == ["action": "playlist", "name": "In", "press": true]); #expect(action("/amvon/playlist/In", [.int(0)]) == nil)
        #expect(action("/amvon/timer/start", [.string("T")]) == ["action": "timer", "do": "start", "name": "T"]); #expect(action("/amvon/prop", [.string("P"), .int(0)]) == ["action": "prop", "name": "P", "on": false]); #expect(action("/amvon/prop/P") == ["action": "prop", "name": "P"])
        #expect(action("/amvon/timer/show/Break", [.int(1)]) == ["action": "timer", "do": "show", "name": "Break"]); #expect(action("/amvon/message", [.string("M"), .int(0)]) == nil); #expect(action("/amvon/stage", [.string("Hi")]) == nil)
        #expect(action("/amvon/transport/audio/seek", [.float(12)]) == ["action": "transport", "layer": "audio", "do": "seek", "seconds": 12.0]); #expect(action("/amvon/slide", [.int(3)]) == ["action": "slideNumber", "number": 3])
        // Everything the page offers as an example is understood.
        for e in OSCSettingsPage.examples { for a in e.address.split(separator: ",") { let p = a.split(separator: " "); #expect(action(String(p[0]), p.dropFirst().map { x in Int(x).map { .int($0) } ?? .string(x.trimmingCharacters(in: .init(charactersIn: "\""))) }) != nil, "\(a)") } }
        #expect(action("/other/next") == nil); #expect(action("/amvon/unknown") == nil); #expect(action("/amvon") == nil); #expect(action("/amvon/slide", [.float(.nan)]) == ["action": "slideNumber", "number": 0])
    }
}
