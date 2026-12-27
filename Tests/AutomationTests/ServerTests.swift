import AppKit
import Foundation
import Testing
import Core
import ProFormat
@testable import Automation

/// A real server on a free local port, closed when the test ends.
@MainActor final class Rig {
    let context = temporaryContext(), api: RemoteAPI, auth: Auth, server: NetworkServer, port: UInt16
    let session: URLSession = { let c = URLSessionConfiguration.ephemeral; c.httpShouldSetCookies = false; c.httpCookieAcceptPolicy = .never; c.timeoutIntervalForRequest = 10; c.urlCache = nil; return URLSession(configuration: c) }()
    init() async throws {
        let api = RemoteAPI(context); self.api = api
        auth = Auth(AccessRecord(control: StoredSecret("ABCD-2345", isCode: true, iterations: 1000), view: StoredSecret("Only watch", isCode: false, iterations: 1000)))
        let server = NetworkServer(auth: auth); self.server = server
        server.handler = { await api.handle($0, $1) }; server.socketHandler = { await api.handle(socket: $0, $1) }; server.names = ["studio.local"]
        server.socketsChanged = { s in DispatchQueue.main.async { MainActor.assumeIsolated { api.isWatched = !s.isEmpty } } }
        api.publish = { server.publish($0, $1) }
        port = await withCheckedContinuation { done in server.stateChanged = { if case .running(let p) = $0 { server.stateChanged = { _ in }; done.resume(returning: p) } }; server.start(address: "127.0.0.1", port: 0) }
    }
    deinit { server.stop() }
    var base: String { "http://127.0.0.1:\(port)" }
    struct Reply { var status: Int, data: Data, headers: [AnyHashable: Any]; var json: [String: Any] { (try? JSONSerialization.jsonObject(with: data)) as? [String: Any] ?? [:] } }
    func call(_ path: String, post: Any? = nil, key: String? = nil, headers: [String: String] = [:]) async throws -> Reply {
        var r = URLRequest(url: URL(string: base + path)!)
        if let post { r.httpMethod = "POST"; r.httpBody = try post as? Data ?? JSONSerialization.data(withJSONObject: post); r.setValue("application/json", forHTTPHeaderField: "Content-Type") }
        if let key { r.setValue("Bearer " + key, forHTTPHeaderField: "Authorization") }
        headers.forEach { r.setValue($1, forHTTPHeaderField: $0) }
        let (d, x) = try await session.data(for: r); let h = x as! HTTPURLResponse
        return Reply(status: h.statusCode, data: d, headers: h.allHeaderFields)
    }
    var controlKey: String { auth.issue(.control, name: "Test").key }
    var viewKey: String { auth.issue(.view, name: "Test").key }
    func act(_ o: [String: Any], _ key: String) async throws -> Reply { try await call("/api/v1/command", post: o, key: key) }
    /// Sends exact bytes, for requests a proper client would refuse to make.
    nonisolated func raw(_ s: String) async -> String {
        let port = port
        return await withCheckedContinuation { done in DispatchQueue.global().async {
            let fd = socket(AF_INET, SOCK_STREAM, 0); defer { close(fd) }
            var a = sockaddr_in(); a.sin_family = sa_family_t(AF_INET); a.sin_port = port.bigEndian; inet_pton(AF_INET, "127.0.0.1", &a.sin_addr)
            var limit = timeval(tv_sec: 5, tv_usec: 0), on: Int32 = 1
            setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, socklen_t(MemoryLayout<timeval>.size)); setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, 4)
            _ = withUnsafePointer(to: &a) { $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { connect(fd, $0, socklen_t(MemoryLayout<sockaddr_in>.size)) } }
            let d = Data(s.utf8); d.withUnsafeBytes { p in var at = 0; while at < p.count { let n = send(fd, p.baseAddress! + at, p.count - at, 0); if n <= 0 { break }; at += n } }
            var out = Data(), b = [UInt8](repeating: 0, count: 65536)
            while true { let n = recv(fd, &b, b.count, 0); if n <= 0 { break }; out.append(contentsOf: b[0..<n]); if s.contains("Connection: close") == false, out.contains(Data("\r\n\r\n".utf8)) { break } }
            done.resume(returning: String(decoding: out, as: UTF8.self))
        } }
    }
    func open(_ key: String) -> URLSessionWebSocketTask {
        var r = URLRequest(url: URL(string: "ws://127.0.0.1:\(port)/api/v1/live")!); r.setValue("Bearer " + key, forHTTPHeaderField: "Authorization")
        let t = session.webSocketTask(with: r); t.resume(); return t
    }
}
extension Data { func contains(_ d: Data) -> Bool { range(of: d) != nil } }
func message(_ t: URLSessionWebSocketTask, _ topic: String, where ok: ([String: Any]) -> Bool = { _ in true }) async throws -> [String: Any] {
    for _ in 0..<60 {
        guard case .string(let s) = try await t.receive(), let o = try JSONSerialization.jsonObject(with: Data(s.utf8)) as? [String: Any], o["topic"] as? String == topic else { continue }
        let body = o["data"] as? [String: Any] ?? o
        if ok(body) { return body }
    }
    throw CocoaError(.featureUnsupported)
}

@MainActor @Suite struct ServerAccess {
    @Test func asksForACode() async throws {
        let r = try await Rig()
        for p in ["status", "libraries", "playlists", "controls", "presentations/x", "live", "nothing"] { #expect(try await r.call("/api/v1/" + p).status == 401, "\(p)") }
        #expect(try await r.call("/api/v1/command", post: ["action": "next"]).status == 401); #expect(try await r.call("/api/v1/status", key: "wrong").status == 401)
        #expect(try await r.call("/api/v1/hello").json["role"] is NSNull)
        for p in ["/", "/stage", "/remote.js", "/stage.js", "/style.css", "/icon.svg"] { let x = try await r.call(p); #expect(x.status == 200); #expect(x.headers["X-Frame-Options"] as? String == "DENY"); #expect((x.headers["Content-Security-Policy"] as? String)?.hasPrefix("default-src 'none'") == true) }
        let font = try await r.call("/unbounded.ttf"); #expect(font.status == 200); #expect(font.headers["Content-Type"] as? String == "font/ttf"); #expect(font.data.starts(with: [0, 1, 0, 0]))
        #expect(try await r.call("/etc/passwd").status == 401)
    }
    @Test func signsInAndOut() async throws {
        let r = try await Rig()
        #expect(try await r.call("/api/v1/login", post: ["password": "nope"]).status == 401); #expect(try await r.call("/api/v1/login", post: ["name": "x"]).status == 400)
        let x = try await r.call("/api/v1/login", post: ["password": "abcd2345", "name": "Phone"]), key = try #require(x.json["token"] as? String)
        let cookie = try #require(x.headers["Set-Cookie"] as? String); #expect(cookie.contains("HttpOnly")); #expect(cookie.contains("SameSite=Strict")); #expect(x.json["role"] as? String == "control")
        #expect(try await r.call("/api/v1/status", headers: ["Cookie": "amvon=" + key]).json["role"] as? String == "control")
        #expect(try await r.call("/api/v1/logout", post: [String: String](), key: key).status == 200); #expect(try await r.call("/api/v1/status", key: key).status == 401)
    }
    @Test func locksAfterWrongCodes() async throws {
        let r = try await Rig(); var last = 0
        for _ in 0..<6 { last = try await r.call("/api/v1/login", post: ["password": "nope"]).status }
        #expect(last == 429); let x = try await r.call("/api/v1/login", post: ["password": "abcd2345"]); #expect(x.status == 429); #expect(x.headers["Retry-After"] != nil)
    }
    @Test func viewersOnlyWatch() async throws {
        let r = try await Rig(), key = r.viewKey; let d = try sample(r.context)
        #expect(try await r.call("/api/v1/status", key: key).json["role"] as? String == "view"); #expect(try await r.call("/api/v1/presentations/" + Catalog.id(d.url), key: key).status == 200)
        for a in ["next", "clearAll", "trigger"] { #expect(try await r.act(["action": a], key).status == 403) }
        #expect(r.context.live.slide == nil)
        let s = r.open(key); try await s.send(.string(#"{"action":"next","request":7}"#)); let x = try await message(s, "reply")
        #expect(x["ok"] as? Bool == false); #expect(x["status"] as? Int == 403); #expect(x["request"] as? Int == 7); #expect(r.context.live.slide == nil); s.cancel(with: .normalClosure, reason: nil)
    }
    @Test func refusesOtherPagesAndNames() async throws {
        let r = try await Rig(), key = r.controlKey, port = r.port
        for o in ["http://evil.example", "null", "https://127.0.0.1:\(port)", "http://127.0.0.1:1", "http://localhost:\(port)"] { #expect(try await r.call("/api/v1/command", post: ["action": "next"], key: key, headers: ["Origin": o]).status == 403, "\(o)") }
        #expect(try await r.call("/api/v1/command", post: ["action": "clearAll"], key: key, headers: ["Origin": r.base]).status == 200)
        #expect(try await r.call("/api/v1/status", key: key, headers: ["Sec-Fetch-Site": "cross-site"]).status == 403)
        #expect(try await r.call("/remote.js", headers: ["Sec-Fetch-Site": "cross-site", "Sec-Fetch-Mode": "no-cors"]).status == 403); #expect(try await r.call("/", headers: ["Sec-Fetch-Site": "cross-site", "Sec-Fetch-Mode": "navigate"]).status == 200)
        // A cookie travels by itself, so it needs proof of where the request comes from. A key in a header does not.
        #expect(try await r.call("/api/v1/command", post: ["action": "clearAll"], headers: ["Cookie": "amvon=" + key]).status == 403); #expect(try await r.call("/api/v1/command", post: ["action": "clearAll"], headers: ["Cookie": "amvon=" + key, "Origin": r.base]).status == 200)
        #expect(try await r.call("/api/v1/command", post: ["action": "clearAll"], key: key, headers: ["Content-Type": "text/plain"]).status == 415)
        for (host, code) in [("evil.example:\(port)", "421"), ("127.0.0.1:1", "421"), ("127.0.0.1", "421"), ("studio.local:\(port)", "200"), ("localhost:\(port)", "200"), ("[::1]:\(port)", "200"), ("192.168.1.9:\(port)", "200"), ("127.0.0.1.evil.example:\(port)", "421"), ("[::1", "421")] {
            #expect(await r.raw("GET / HTTP/1.1\r\nHost: \(host)\r\nConnection: close\r\n\r\n").hasPrefix("HTTP/1.1 \(code) "), "\(host)")
        }
        #expect(await r.raw("GET / HTTP/1.1\r\nConnection: close\r\n\r\n").hasPrefix("HTTP/1.1 421"))
        #expect(await r.raw("OPTIONS /api/v1/command HTTP/1.1\r\nHost: 127.0.0.1:\(port)\r\nConnection: close\r\n\r\n").hasPrefix("HTTP/1.1 405"))
        let upgrade = "GET /api/v1/live HTTP/1.1\r\nHost: 127.0.0.1:\(port)\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nCookie: amvon=\(key)\r\n"
        #expect(await r.raw(upgrade + "Origin: http://evil.example\r\n\r\n").hasPrefix("HTTP/1.1 403")); #expect(await r.raw(upgrade + "\r\n").hasPrefix("HTTP/1.1 403")); #expect(await r.raw(upgrade + "Origin: \(r.base)\r\n\r\n").hasPrefix("HTTP/1.1 101"))
    }
    @Test func survivesBrokenAndHugeRequests() async throws {
        let r = try await Rig(), key = r.controlKey, head = "Host: 127.0.0.1:\(r.port)\r\n"
        for (s, code) in [("nonsense\r\n\r\n", 400), ("GET / HTTP/1.1\r\nHost: a\r\nHost: b\r\n\r\n", 400), ("POST /api/v1/command HTTP/1.1\r\n\(head)Content-Length: 100000000\r\n\r\n", 413), ("GET / HTTP/1.1\r\n\(head)X: \(String(repeating: "a", count: 40_000))\r\n\r\n", 431), ("POST / HTTP/1.1\r\n\(head)Transfer-Encoding: chunked\r\n\r\n", 501)] { #expect(await r.raw(s).hasPrefix("HTTP/1.1 \(code) "), "\(code)") }
        #expect(try await r.call("/api/v1/command", post: Data("{not json".utf8), key: key).status == 400); #expect(try await r.call("/api/v1/command", post: ["a"], key: key).status == 400)
        #expect(try await r.call("/api/v1/command", post: Data(count: 60_000), key: key).status == 400); #expect(try await r.act(["action": 5], key).status == 400); #expect(try await r.act(["action": "format disk"], key).status == 400)
        let s = r.open(key); _ = try await message(s, "live"); try await s.send(.string(String(repeating: "x", count: 100_000))); #expect(await (try? message(s, "reply")) == nil); #expect(s.closeCode.rawValue == 1009)
        #expect(try await r.call("/api/v1/status", key: key).status == 200)
    }
    @Test func forgettingADeviceClosesItsSocket() async throws {
        let r = try await Rig(), d = r.auth.issue(.control, name: "Lost phone"), s = r.open(d.key); _ = try await message(s, "live")
        r.auth.revoke([d.device.id]); #expect(await (try? message(s, "reply")) == nil); #expect(s.closeCode.rawValue == 4401)
    }
}

@MainActor @Suite struct ServerContent {
    @Test func listsLibrariesAndSlides() async throws {
        let r = try await Rig(), key = r.controlKey, d = try sample(r.context), id = Catalog.id(d.url)
        let libraries = try #require(try await r.call("/api/v1/libraries", key: key).json["libraries"] as? [[String: Any]]); #expect(libraries.first?["count"] as? Int == 1)
        let inside = try await r.call("/api/v1/libraries/\(libraries[0]["id"]!)?search=SAM", key: key).json["presentations"] as? [[String: Any]]; #expect(inside?.first?["id"] as? String == id)
        #expect((try await r.call("/api/v1/libraries/\(libraries[0]["id"]!)?search=other", key: key).json["presentations"] as? [Any])?.isEmpty == true)
        let p = try await r.call("/api/v1/presentations/" + id, key: key), slides = try #require(p.json["slides"] as? [[String: Any]])
        #expect(slides.map { $0["text"] as? String } == ["First words", "Second words", "Third words"]); #expect(!String(decoding: p.data, as: UTF8.self).contains(r.context.workspace.root.path))
        let path = "/api/v1/presentations/\(id)/slides/\(slides[1]["slide"]!)/thumbnail?width=200", t = try await r.call(path, key: key)
        #expect(t.headers["Content-Type"] as? String == "image/jpeg"); #expect(NSBitmapImageRep(data: t.data).map { [$0.pixelsWide, $0.pixelsHigh] } == [200, 113])
        #expect(try await r.call(path, key: key, headers: ["If-None-Match": try #require(t.headers["Etag"] as? String)]).status == 304)
        var list = Playlist(name: "Sunday"); list.items = [PlaylistItem(name: "Start", content: .header(.white)), PlaylistItem(name: "Sample", content: .presentation(path: d.url.path, arrangement: nil)), PlaylistItem(name: "Elsewhere", content: .presentation(path: "/etc/hosts", arrangement: nil))]
        r.context.workspace.playlists.items = [list]
        let items = try await r.call("/api/v1/playlists/\(list.id)", key: key).json["items"] as? [[String: Any]]
        #expect(items?.map { $0["kind"] as? String } == ["header", "presentation", "presentation"]); #expect(items?[1]["presentation"] as? String == id); #expect(items?[2]["presentation"] is NSNull)
    }
    @Test func opensNothingOutsideLibraries() async throws {
        let r = try await Rig(), key = r.controlKey, ws = r.context.workspace, outside = ws.root.appendingPathComponent("Secret.pro")
        try ProPresentation(name: "Secret").encoded().write(to: outside)
        try FileManager.default.createSymbolicLink(at: ws.libraries[0].url.appendingPathComponent("Link.pro"), withDestinationURL: outside)
        #expect(((try await r.call("/api/v1/libraries/\(Catalog.id(ws.libraries[0].url))", key: key)).json["presentations"] as? [Any])?.isEmpty == true)
        for p in [Catalog.id(outside), Catalog.id(ws.libraries[0].url.appendingPathComponent("Link.pro")), "..%2F..%2FSecret", "%2Fetc%2Fpasswd", ".."] { #expect(try await r.call("/api/v1/presentations/" + p, key: key).status == 404, "\(p)") }
        #expect(try await r.act(["action": "trigger", "presentation": outside.path], key).status == 404)
    }
    @Test func runsEveryAction() async throws {
        let r = try await Rig(), key = r.controlKey, c = r.context, d = try sample(c), id = Catalog.id(d.url)
        func ok(_ o: [String: Any], _ line: Int = #line) async throws { let x = try await r.act(o, key); #expect(x.status == 200, "line \(line): \(x.json)") }
        try await ok(["action": "next"]); #expect(c.live.slide?.index == 0); try await ok(["action": "next"]); try await ok(["action": "previous"]); #expect(c.live.slide?.index == 0); #expect(try await r.act(["action": "previous"], key).status == 409)
        try await ok(["action": "trigger", "presentation": id, "position": 2]); #expect(c.live.slide?.index == 2); try await ok(["action": "slideNumber", "number": 1]); #expect(c.live.slide?.index == 0)
        try await ok(["action": "trigger", "presentation": id, "slide": d.content.sequence()[1].cue.id]); #expect(c.live.slide?.index == 1); #expect(try await r.act(["action": "trigger", "presentation": id, "position": 9], key).status == 404)
        // A presentation that is an announcement plays on its own layer, whoever asks for it.
        #expect(try await r.call("/api/v1/presentations/\(id)", key: key).json["announcement"] as? Bool == false); d.edit("Announce") { $0.isAnnouncement = true }; #expect(try await r.call("/api/v1/presentations/\(id)", key: key).json["announcement"] as? Bool == true)
        try await ok(["action": "trigger", "presentation": id, "position": 2]); #expect(c.live.announcement?.index == 2); #expect(c.live.slide?.index == 1)
        try await ok(["action": "clear", "layer": "announcements"]); #expect(c.live.announcement == nil); d.edit("Back") { $0.isAnnouncement = false }
        try await ok(["action": "clear", "layer": "slide"]); #expect(c.live.slide == nil); #expect(try await r.act(["action": "clear", "layer": "roof"], key).status == 404)
        let look = LookSpec(name: "Wide"), p = PropSpec(name: "Logo", slide: Data()); var macro = MacroSpec(name: "Hello"); macro.commands = [sign("from macro")]
        c.workspace.looks.items.append(look); c.workspace.props.items = [p]; c.workspace.macros.items = [macro]
        try await ok(["action": "look", "name": "wide"]); #expect(c.live.lookID == look.id); try await ok(["action": "macro", "id": macro.id]); #expect(c.live.props.contains(signID("from macro")))
        c.live.props = []; try await ok(["action": "prop", "name": "Logo"]); #expect(c.live.props == [p.id]); try await ok(["action": "prop", "name": "Logo"]); #expect(c.live.props.isEmpty)
        for gone in ["message", "stageMessage", "clearGroup"] { #expect(try await r.act(["action": gone, "name": "x", "text": "x"], key).status == 400) }
        let audio = MediaItem(name: "Song", path: "/x.mp3", kind: .audio); var bin = MediaPlaylist(name: "Music", isAudio: true); bin.items = [audio]; c.workspace.media.items = [bin]
        try await ok(["action": "audio", "id": audio.id.uuidString]); #expect(c.live.audio?.item == audio); #expect(try await r.act(["action": "media", "id": audio.id.uuidString], key).status == 404)
        var dj = MediaPlaylist(name: "Entrance", isAudio: true); dj.dj = DJRules(.back); c.workspace.media.items.append(dj); var pressed: [Command] = []; c.commands.register { if case .playlist = $0 { pressed.append($0); return true }; return false }
        try await ok(["action": "playlist", "name": "entrance"]); try await ok(["action": "playlist", "id": dj.id.uuidString, "press": true]); #expect(pressed == [.playlist(dj.id, .play), .playlist(dj.id, .press)]); #expect(try await r.act(["action": "playlist", "name": "Music"], key).status == 404)
        #expect(try await r.act(["action": "transport", "layer": "audio", "do": "pause"], key).status == 409)
        let deck = Deck(); c.playback = deck; try await ok(["action": "transport", "layer": "audio", "do": "seek", "seconds": 12.5]); #expect(deck.done == [.seek(12.5)]); #expect(try await r.act(["action": "transport", "layer": "slide", "do": "play"], key).status == 400)
        let timer = TimerSpec(name: "Break", kind: .countdown(seconds: 60)); c.workspace.timers.items = [timer]; var asked: [Command] = []; c.commands.register { switch $0 { case .timer, .showTimer: asked.append($0); return true; default: return false } }
        for what in ["start", "show", "hide"] { try await ok(["action": "timer", "name": "Break", "do": what]) }; #expect(asked == [.timer(timer.id, .start), .showTimer(timer.id, on: true), .showTimer(timer.id, on: false)]); #expect(try await r.act(["action": "timer", "name": "Break", "do": "dance"], key).status == 400)
        c.live.shownTimer = LiveTimer(id: timer.id, slide: ProSlide(size: ProSize(1920, 1080))); let on = try #require(try await r.call("/api/v1/status", key: key).json["live"] as? [String: Any]); #expect(on["timer"] as? String == timer.id.uuidString); #expect((on["layers"] as? [String: Bool])?["timers"] == true)
        for name in ["timers", "messages"] { c.live.shownTimer = LiveTimer(id: timer.id, slide: ProSlide(size: ProSize(1920, 1080))); try await ok(["action": "clear", "layer": name]); #expect(c.live.shownTimer == nil) }
        try await ok(["action": "clearAll"]); #expect(c.live.audio == nil)
        let controls = try await r.call("/api/v1/controls", key: key).json; #expect((controls["timers"] as? [[String: Any]])?.first?["name"] as? String == "Break"); #expect(controls["messages"] == nil && controls["clearGroups"] == nil)
    }
    @Test func sendsLiveUpdates() async throws {
        let r = try await Rig(), d = try sample(r.context), s = r.open(r.controlKey)
        #expect(try await message(s, "live")["slide"] is NSNull)
        try await s.send(.string(#"{"action":"next","request":"a"}"#))
        let x = try await message(s, "live") { !($0["slide"] is NSNull) }["slide"] as? [String: Any]
        #expect(x?["text"] as? String == "First words"); #expect(x?["nextText"] as? String == "Second words"); #expect(x?["presentation"] as? String == Catalog.id(d.url))
        r.context.live.timerText = [:]; let t = TimerSpec(name: "T", kind: .countdown(seconds: 5)); r.context.workspace.timers.items = [t]; r.context.live.timerText[t.id] = "0:05"
        #expect((try await message(s, "clock") { ($0["timers"] as? [String: String])?.isEmpty == false }["timers"] as? [String: String]) == [t.id.uuidString: "0:05"])
        r.context.live.clearSlide(); #expect(try await message(s, "live") { $0["slide"] is NSNull }["slide"] is NSNull)
        let late = r.open(r.viewKey); #expect(try await message(late, "clock")["timers"] != nil); s.cancel(with: .normalClosure, reason: nil); late.cancel(with: .normalClosure, reason: nil)
    }
}
extension LiveState { @MainActor func clearSlide() { clear(.slide) } }
@MainActor final class Deck: PlaybackController {
    var done: [PlaybackAction] = [], status: PlaybackStatus? = PlaybackStatus(position: 0, duration: 100, isPlaying: true)
    func playback(_ layer: OutputLayer) -> PlaybackStatus? { layer == .audio ? status : nil }
    func perform(_ action: PlaybackAction, on layer: OutputLayer) -> Bool { done.append(action); return true }
}
