import Foundation
import Network

/// HTTP and WebSocket on one port. Everything here runs on `queue`; requests that passed the checks go to `handler`.
final class NetworkServer: @unchecked Sendable {
    enum State: Equatable, Sendable { case stopped, starting, running(port: UInt16), failed(String) }
    typealias Handler = @Sendable (HTTPRequest, PairedDevice) async -> HTTPResponse
    typealias SocketHandler = @Sendable (String, PairedDevice) async -> Data
    static let maxClients = 96, maxPerAddress = 24

    let auth: Auth
    var handler: Handler = { _, _ in .error(404, "Not found") }
    var socketHandler: SocketHandler = { _, _ in Data() }
    /// Called on any thread.
    var stateChanged: @Sendable (State) -> Void = { _ in }
    var socketsChanged: @Sendable ([UUID: Int]) -> Void = { _ in }
    /// Names besides addresses and `localhost` this Mac answers to.
    var names: Set<String> = []

    fileprivate let queue = DispatchQueue(label: "amvon.network", qos: .userInitiated)
    fileprivate let passwordQueue = DispatchQueue(label: "amvon.network.password", qos: .userInitiated)
    private var listener: NWListener?, clients: [ObjectIdentifier: Client] = [:], timer: DispatchSourceTimer?
    fileprivate var port: UInt16 = 0, latest: [(topic: String, data: Data)] = []

    init(auth: Auth) {
        self.auth = auth
        auth.revoked = { [weak self] ids in self?.drop(ids) }
    }

    /// `address` nil listens on every network. Port 0 picks a free one.
    func start(address: String?, port wanted: UInt16) {
        queue.async { [self] in
            shutDown()
            let tcp = NWProtocolTCP.Options(); tcp.noDelay = true; tcp.enableKeepalive = true
            let p = NWParameters(tls: nil, tcp: tcp); p.allowLocalEndpointReuse = true
            let nwPort = NWEndpoint.Port(rawValue: wanted) ?? .any
            do {
                let l: NWListener
                if let address { p.requiredLocalEndpoint = .hostPort(host: NWEndpoint.Host(address), port: nwPort); l = try NWListener(using: p) } else { l = try NWListener(using: p, on: nwPort) }
                l.newConnectionLimit = NWListener.InfiniteConnectionLimit
                l.stateUpdateHandler = { [weak self, weak l] s in
                    guard let self, let l, l === self.listener else { return }
                    switch s {
                    case .ready: self.port = l.port?.rawValue ?? wanted; self.stateChanged(.running(port: self.port))
                    case .failed(let e), .waiting(let e): self.shutDown(); self.stateChanged(.failed(Self.explain(e, port: wanted)))
                    default: break
                    }
                }
                l.newConnectionHandler = { [weak self] c in self?.accept(c) }
                listener = l; stateChanged(.starting); l.start(queue: queue)
                let t = DispatchSource.makeTimerSource(queue: queue); t.schedule(deadline: .now() + 5, repeating: 5)
                t.setEventHandler { [weak self] in self?.clients.values.forEach { $0.tick() } }
                t.resume(); timer = t
            } catch { stateChanged(.failed(Self.explain(error, port: wanted))) }
        }
    }
    func stop() { queue.async { self.shutDown(); self.stateChanged(.stopped) } }
    private func shutDown() {
        timer?.cancel(); timer = nil
        listener?.stateUpdateHandler = nil; listener?.newConnectionHandler = nil; listener?.cancel(); listener = nil
        clients.values.forEach { $0.cancel() }; clients = [:]; port = 0; reportSockets()
    }
    private static func explain(_ e: Error, port: UInt16) -> String {
        if case NWError.posix(let c)? = e as? NWError {
            if c == .EADDRINUSE { return "Port \(port) is already used by another program. Choose another port." }
            if c == .EADDRNOTAVAIL { return "This network is not connected now." }
            if c == .EACCES { return "macOS does not allow port \(port). Choose one above 1024." }
        }
        return e.localizedDescription
    }
    private func accept(_ c: NWConnection) {
        let address = Self.address(c.endpoint)
        guard clients.count < Self.maxClients, clients.values.filter({ $0.address == address }).count < Self.maxPerAddress else { c.cancel(); return }
        let client = Client(c, address: address, server: self)
        clients[ObjectIdentifier(client)] = client
        client.start()
    }
    static func address(_ e: NWEndpoint) -> String {
        guard case .hostPort(let h, _) = e else { return "?" }
        return "\(h)".split(separator: "%").first.map(String.init) ?? "?"
    }
    fileprivate func remove(_ c: Client) { if clients.removeValue(forKey: ObjectIdentifier(c)) != nil, c.device != nil { reportSockets() } }
    fileprivate func reportSockets() {
        socketsChanged(clients.values.reduce(into: [:]) { if let d = $1.device { $0[d.id, default: 0] += 1 } })
    }
    private func drop(_ ids: Set<UUID>) { queue.async { self.clients.values.filter { $0.device.map { ids.contains($0.id) } ?? false }.forEach { $0.closeSocket(4401) } } }

    /// Sends the full state of a topic to every open socket, and to each new one when it connects.
    func publish(_ topic: String, _ data: Data) {
        queue.async { [self] in
            if let i = latest.firstIndex(where: { $0.topic == topic }) { latest[i].data = data } else { latest.append((topic, data)) }
            clients.values.forEach { $0.push(topic, data) }
        }
    }

    // MARK: Checks
    enum Decision { case reply(HTTPResponse), login, logout(PairedDevice), hello(PairedDevice?), pass(PairedDevice), upgrade(PairedDevice) }

    /// Every request passes here before anything is read or done.
    func check(_ r: HTTPRequest) -> Decision {
        guard let host = r.header("host")?.lowercased(), isOwn(host) else { return .reply(.error(421, "Open this page by the address shown in Amvon", closes: true)) }
        let origin = r.header("origin")?.lowercased(), site = r.header("sec-fetch-site")?.lowercased()
        if let origin, origin != "http://" + host { return .reply(.error(403, "Requests from other web pages are not accepted", closes: true)) }
        guard ["GET", "HEAD", "POST"].contains(r.method) else { return .reply(.error(405, "Use GET or POST", closes: true)) }
        let page = r.method == "POST" ? nil : WebPages.file(r.path).map { p in var p = p; p.headers.append(("Content-Security-Policy", Self.policy(host))); return p }
        if let site, site == "cross-site" || site == "same-site", page == nil || r.header("sec-fetch-mode") != "navigate" { return .reply(.error(403, "Requests from other web pages are not accepted", closes: true)) }
        if let page { return .reply(page) }
        // JSON cannot be sent by a form on a hostile page.
        if r.method == "POST", r.header("content-type")?.lowercased().split(separator: ";").first?.trimmingCharacters(in: .whitespaces) != "application/json" { return .reply(.error(415, "Send JSON with Content-Type: application/json")) }

        var key = r.cookies["amvon"], byCookie = true
        if let a = r.header("authorization") { key = a.lowercased().hasPrefix("bearer ") ? a.dropFirst(7).trimmingCharacters(in: .whitespaces) : nil; byCookie = false }
        let device = key.flatMap(auth.device)
        if r.path == "/api/v1/login" { return r.method == "POST" ? .login : .reply(.error(405, "Use POST")) }
        if r.path == "/api/v1/hello" { return .hello(device) }
        guard let device else { return .reply(.error(401, "Sign in first")) }
        if byCookie, r.method == "POST" || r.wantsWebSocket, origin == nil { return .reply(.error(403, "The Origin header is missing")) }
        if r.path == "/api/v1/logout" { return r.method == "POST" ? .logout(device) : .reply(.error(405, "Use POST")) }
        if r.path == "/api/v1/live" { return r.wantsWebSocket ? .upgrade(device) : .reply(.error(400, "Open this address as a WebSocket")) }
        if r.method == "POST", device.role != .control { return .reply(.error(403, "This device can only watch")) }
        return .pass(device)
    }
    /// A hostile page can point its own name at this Mac, so names we do not know are refused. Plain addresses are safe.
    private func isOwn(_ host: String) -> Bool {
        var name = host, given = "80"
        if host.hasPrefix("[") {
            guard let end = host.firstIndex(of: "]") else { return false }
            name = String(host[host.index(after: host.startIndex)..<end]); let rest = host[host.index(after: end)...]
            guard rest.isEmpty || rest.hasPrefix(":") else { return false }
            if !rest.isEmpty { given = String(rest.dropFirst()) }
        } else if let c = host.firstIndex(of: ":") { name = String(host[..<c]); given = String(host[host.index(after: c)...]) }
        return given == String(port) && (isAddress(name) || name == "localhost" || names.contains(name))
    }
    static let safety: [(String, String)] = [
        ("X-Content-Type-Options", "nosniff"), ("X-Frame-Options", "DENY"), ("Referrer-Policy", "no-referrer"), ("Cross-Origin-Resource-Policy", "same-origin"), ("Cross-Origin-Opener-Policy", "same-origin"),
    ]
    /// Older Safari does not count a WebSocket to the same address as `'self'`, so it is named.
    static func policy(_ host: String) -> String { "default-src 'none'; script-src 'self'; style-src 'self'; img-src 'self'; font-src 'self'; connect-src 'self' ws://\(host); base-uri 'none'; form-action 'none'; frame-ancestors 'none'" }
    static func cookie(_ key: String) -> String { "amvon=\(key); Path=/; HttpOnly; SameSite=Strict; Max-Age=\(key.isEmpty ? 0 : Int(Auth.lifetime))" }
    static func hello(_ d: PairedDevice?) -> HTTPResponse { .json(["app": "Amvon", "api": 1, "role": d?.role.rawValue as Any? ?? NSNull()]) }
}

/// One connection. Used only on the server's queue.
private final class Client: @unchecked Sendable {
    let connection: NWConnection, address: String
    unowned let server: NetworkServer
    private var parser = HTTPParser(), busy = false, closed = false, isHead = false
    private var requestStarted: Date?, lastReceived = Date(), lingering = false, drained = 0
    // After the upgrade
    private(set) var device: PairedDevice?
    private var reader = WebSocket.Reader(), sending = false, waiting: [(topic: String, data: Data)] = [], replies: [Data] = [], inbox: [String] = [], lastPing = Date()

    init(_ c: NWConnection, address: String, server: NetworkServer) { connection = c; self.address = address; self.server = server }
    func start() {
        connection.stateUpdateHandler = { [weak self] s in switch s { case .failed, .cancelled: self?.cancel(); default: break } }
        connection.start(queue: server.queue); receive()
    }
    func cancel() {
        guard !closed else { return }
        closed = true; connection.stateUpdateHandler = nil; connection.cancel(); server.remove(self); device = nil
    }
    func tick() {
        guard !lingering else { return }
        let now = Date()
        if device != nil {
            if now.timeIntervalSince(lastReceived) > 60 { cancel() } else if now.timeIntervalSince(lastPing) > 20 { lastPing = now; raw(WebSocket.frame(9, Data())) }
        } else if let s = requestStarted, now.timeIntervalSince(s) > 10, !busy { finish(.error(408, "The request took too long", closes: true)) }
        else if !busy, now.timeIntervalSince(lastReceived) > 75 { cancel() }
    }
    private func receive() {
        connection.receive(minimumIncompleteLength: 1, maximumLength: 32 << 10) { [weak self] data, _, done, error in
            guard let self, !self.closed else { return }
            if self.lingering {
                self.drained += data?.count ?? 0
                if error != nil || done || self.drained > 4 << 20 { self.cancel() } else { self.receive() }
                return
            }
            if let data, !data.isEmpty {
                self.lastReceived = Date()
                if self.device != nil { self.reader.append(data); self.readFrames() } else {
                    if self.parser.isEmpty { self.requestStarted = Date() }
                    self.parser.append(data)
                    if self.busy, self.parser.buffer.count > HTTPParser.maxHeader + HTTPParser.maxBody { self.cancel(); return }
                    self.pump()
                }
            }
            if error != nil || done { self.cancel() } else if !self.closed { self.receive() }
        }
    }
    private func pump() {
        guard !busy, !closed, !lingering, device == nil else { return }
        do {
            guard let r = try parser.next() else { return }
            requestStarted = nil; busy = true; isHead = r.method == "HEAD"; handle(r)
        } catch let e as HTTPError { finish(.error(e.status, e.message, closes: true)) } catch { cancel() }
    }
    private func finish(_ response: HTTPResponse) {
        var r = response; r.headers += NetworkServer.safety
        if !r.headers.contains(where: { $0.0 == "Content-Security-Policy" }) { r.headers.append(("Content-Security-Policy", "default-src 'none'; frame-ancestors 'none'")) }
        if !r.headers.contains(where: { $0.0 == "Cache-Control" }) { r.headers.append(("Cache-Control", "no-store")) }
        guard !r.closes else { sendLast(r.encoded(head: isHead)); return }
        connection.send(content: r.encoded(head: isHead), completion: .contentProcessed { [weak self] e in
            guard let self else { return }
            if e != nil { self.cancel(); return }
            self.busy = false
            if !self.parser.isEmpty { self.requestStarted = Date() }
            self.pump()
        })
    }
    /// Closing while the other side is still sending would make the system drop our last words, so the rest is read and thrown away first.
    private func sendLast(_ d: Data) {
        lingering = true
        connection.send(content: d, contentContext: .finalMessage, isComplete: true, completion: .contentProcessed { [weak self] e in if e != nil { self?.cancel() } })
        server.queue.asyncAfter(deadline: .now() + 2) { [weak self] in self?.cancel() }
    }
    private func handle(_ r: HTTPRequest) {
        func done(_ x: HTTPResponse) { var x = x; if !r.keepsAlive { x.closes = true }; finish(x) }
        let server = server
        switch server.check(r) {
        case .reply(let x): done(x)
        case .hello(let d): done(NetworkServer.hello(d))
        case .logout(let d):
            server.auth.revoke([d.id])
            var x = HTTPResponse.json(["ok": true]); x.headers.append(("Set-Cookie", NetworkServer.cookie(""))); done(x)
        case .login:
            guard let o = (try? JSONSerialization.jsonObject(with: r.body)) as? [String: Any], let password = o["password"] as? String, !password.isEmpty, password.utf8.count <= 200 else { return done(.error(400, "Send a password")) }
            let name = (o["name"] as? String).flatMap { $0.isEmpty ? nil : $0 } ?? "Device", address = address
            server.passwordQueue.async { [weak self] in
                let result = server.auth.login(password, name: name, client: address)
                server.queue.async {
                    guard self != nil else { return }
                    switch result {
                    case .success(let s):
                        var x = HTTPResponse.json(["role": s.device.role.rawValue, "token": s.key]); x.headers.append(("Set-Cookie", NetworkServer.cookie(s.key))); done(x)
                    case .failure(.wait(let n)): var x = HTTPResponse.error(429, "Too many attempts. Try again in \(n) seconds."); x.headers.append(("Retry-After", String(n))); done(x)
                    case .failure(.notSet): done(.error(503, "Remote control has no password yet"))
                    case .failure(.wrong): done(.error(401, "This code is not right"))
                    }
                }
            }
        case .pass(let d):
            let handler = server.handler
            Task { [weak self] in
                let x = await handler(r, d)
                server.queue.async { if let self, !self.closed, !self.lingering { done(x) } }
            }
        case .upgrade(let d):
            do {
                let x = try WebSocket.handshake(r)
                device = d; busy = false; lastPing = Date(); reader.append(parser.takeRest())
                raw(x.encoded()); server.reportSockets(); server.latest.forEach { push($0.topic, $0.data) }; readFrames()
            } catch let e as HTTPError { done(.error(e.status, e.message)) } catch { cancel() }
        }
    }

    // MARK: WebSocket
    private func raw(_ d: Data) { connection.send(content: d, completion: .contentProcessed { [weak self] e in if e != nil { self?.cancel() } }) }
    func closeSocket(_ code: UInt16) {
        guard !closed, !lingering else { return }
        device = nil; waiting = []; replies = []; inbox = []
        sendLast(WebSocket.close(code)); server.reportSockets()
    }
    /// Newer state replaces state that has not left yet, so a slow phone gets fewer updates instead of late ones.
    func push(_ topic: String, _ data: Data) {
        guard device != nil else { return }
        if let i = waiting.firstIndex(where: { $0.topic == topic }) { waiting[i].data = data } else { waiting.append((topic, data)) }
        flush()
    }
    private func flush() {
        guard !sending, !closed, !lingering, let next = !replies.isEmpty ? replies.removeFirst() : !waiting.isEmpty ? waiting.removeFirst().data : nil else { return }
        sending = true
        connection.send(content: WebSocket.text(next), completion: .contentProcessed { [weak self] e in
            guard let self else { return }
            self.sending = false
            if e != nil { self.cancel() } else { self.flush() }
        })
    }
    private func readFrames() {
        do {
            while !closed, !lingering, let m = try reader.next() {
                switch m {
                case .text(let s): inbox.append(s); if inbox.count > 50 { closeSocket(1008); return }; work()
                case .ping(let d): raw(WebSocket.frame(10, d))
                case .pong: break
                case .close: closeSocket(1000); return
                }
            }
        } catch let e as WebSocket.ProtocolError { closeSocket(e.code) } catch { cancel() }
    }
    private func work() {
        guard !busy, !closed, !inbox.isEmpty, let d = device else { return }
        busy = true
        let text = inbox.removeFirst(), handler = server.socketHandler, server = server
        Task { [weak self] in
            let reply = await handler(text, d)
            server.queue.async { guard let self, !self.closed, !self.lingering else { return }; self.busy = false; self.replies.append(reply); self.flush(); self.work() }
        }
    }
}
