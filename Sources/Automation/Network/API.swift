import AppKit
import AVFoundation
import Combine
import Core
import Render
import ProFormat

/// Answers requests that passed the server's checks and publishes live state. The format is described in docs/API.md.
@MainActor final class RemoteAPI {
    let context: AppContext, catalog: Catalog, actions: RemoteActions
    var publish: (String, Data) -> Void = { _, _ in }
    /// Nothing is computed for sockets while there are none.
    var isWatched = false { didSet { if isWatched, !oldValue { last = [:]; revision += 1; refresh() } } }
    private var bag: Set<AnyCancellable> = [], last: [String: Data] = [:], revision = 0, scheduled = false, ticker: Timer?
    private let thumbnails = Thumbnails()

    init(_ c: AppContext) {
        context = c; catalog = Catalog(c); actions = RemoteActions(c, catalog: catalog)
        c.live.objectWillChange.sink { [weak self] _ in self?.schedule() }.store(in: &bag)
        c.documents.$current.dropFirst().sink { [weak self] _ in self?.schedule() }.store(in: &bag)
        let ws = c.workspace
        let lists: [AnyPublisher<Void, Never>] = [ws.playlists.objectWillChange, ws.timers.objectWillChange, ws.messages.objectWillChange, ws.props.objectWillChange, ws.macros.objectWillChange, ws.clearGroups.objectWillChange, ws.looks.objectWillChange, ws.media.objectWillChange, ws.objectWillChange].map { $0.map { _ in }.eraseToAnyPublisher() }
        Publishers.MergeMany(lists).sink { [weak self] _ in self?.revision += 1; self?.schedule() }.store(in: &bag)
    }
    /// At most ten updates a second, however fast things change.
    private func schedule() {
        guard isWatched, !scheduled else { return }
        scheduled = true
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.1) { [weak self] in MainActor.assumeIsolated { self?.scheduled = false; self?.refresh() } }
    }
    func refresh() {
        guard isWatched else { return }
        send("live", live()); send("clock", clock()); send("lists", ["revision": revision])
        // Positions move without LiveState changing.
        let moving = [OutputLayer.media, .audio].contains { context.playback?.playback($0)?.isPlaying == true }
        if moving, ticker == nil { ticker = .scheduledTimer(withTimeInterval: 0.5, repeats: true) { [weak self] _ in MainActor.assumeIsolated { guard let self else { return }; if self.isWatched { self.refresh() } else { self.stopTicker() } } } } else if !moving { stopTicker() }
    }
    private func stopTicker() { ticker?.invalidate(); ticker = nil }
    private func send(_ topic: String, _ value: [String: Any]) {
        guard let d = try? JSONSerialization.data(withJSONObject: ["topic": topic, "data": value], options: [.sortedKeys, .withoutEscapingSlashes]), d != last[topic] else { return }
        last[topic] = d; publish(topic, d)
    }

    // MARK: Requests
    func handle(_ r: HTTPRequest, _ device: PairedDevice) async -> HTTPResponse {
        do {
            let s = r.segments
            guard s.count >= 3, s[0] == "api", s[1] == "v1" else { throw ActionError(status: 404, message: "Not found") }
            if s[2] == "command", s.count == 3 {
                guard r.method == "POST" else { throw ActionError(status: 405, message: "Use POST") }
                guard device.role == .control else { throw ActionError(status: 403, message: "This device can only watch") }
                guard let o = (try? JSONSerialization.jsonObject(with: r.body)) as? [String: Any] else { throw ActionError(status: 400, message: "This is not a JSON object") }
                try actions.run(o); return .json(["ok": true])
            }
            guard r.method != "POST" else { throw ActionError(status: 405, message: "Use GET") }
            switch (s[2], s.count) {
            case ("status", 3): return .json(["app": "Amvon", "api": 1, "role": device.role.rawValue, "live": live(), "clock": clock(), "revision": revision])
            case ("libraries", 3): return .json(["libraries": context.workspace.libraries.map { ["id": Catalog.id($0.url), "name": $0.name, "count": catalog.presentations(in: $0).count] }])
            case ("libraries", 4):
                guard let l = catalog.library(s[3]) else { throw ActionError(status: 404, message: "There is no such library") }
                let q = (r.query["search"] ?? "").trimmingCharacters(in: .whitespaces)
                let all = catalog.presentations(in: l).filter { q.isEmpty || $0.deletingPathExtension().lastPathComponent.localizedStandardContains(q) }
                return .json(["id": s[3], "name": l.name, "presentations": all.map { ["id": Catalog.id($0), "name": $0.deletingPathExtension().lastPathComponent] }])
            case ("playlists", 3): return .json(["playlists": context.workspace.playlists.items.map(playlist)])
            case ("playlists", 4):
                guard let p = context.workspace.playlists.items.first(where: { $0.id.uuidString.caseInsensitiveCompare(s[3]) == .orderedSame }) else { throw ActionError(status: 404, message: "There is no such playlist") }
                return .json(playlist(p))
            case ("presentations", 4): return .json(presentation(try catalog.document(s[3]), id: s[3]))
            case ("presentations", 7) where s[4] == "slides" && s[6] == "thumbnail": return try await thumbnail(try catalog.document(s[3]), cue: s[5], r)
            case ("controls", 3): return .json(controls())
            default: throw ActionError(status: 404, message: "Not found")
            }
        } catch let e as ActionError { return .error(e.status, e.message) } catch { return .error(503, "This did not work") }
    }
    /// One WebSocket message: the same object as for `POST /api/v1/command`, with an optional `id` that comes back in the reply.
    func handle(socket text: String, _ device: PairedDevice) -> Data {
        var reply: [String: Any] = ["topic": "reply"]
        do {
            guard let o = (try? JSONSerialization.jsonObject(with: Data(text.utf8))) as? [String: Any] else { throw ActionError(status: 400, message: "This is not a JSON object") }
            if let i = o["request"] as? Int { reply["request"] = i } else if let i = o["request"] as? String { reply["request"] = String(i.prefix(64)) }
            guard device.role == .control else { throw ActionError(status: 403, message: "This device can only watch") }
            try actions.run(o); reply["ok"] = true
        } catch { let e = error as? ActionError; reply["ok"] = false; reply["status"] = e?.status ?? 503; reply["error"] = e?.message ?? "This did not work" }
        return (try? JSONSerialization.data(withJSONObject: reply, options: [.sortedKeys, .withoutEscapingSlashes])) ?? Data("{}".utf8)
    }

    // MARK: State
    static func text(_ s: ProSlide?) -> String {
        // Text boxes are stored back to front; people read them top to bottom.
        (s?.elements ?? []).filter { !$0.isHidden && $0.opacity > 0 }.map { (y: $0.frame.y, text: RichText.plain($0).replacingOccurrences(of: "\u{2028}", with: "\n").trimmingCharacters(in: .whitespacesAndNewlines)) }.filter { !$0.text.isEmpty }.sorted { $0.y < $1.y }.map(\.text).joined(separator: "\n")
    }
    private func hex(_ c: ProColor?) -> Any { c.map { c in "#" + [c.r, c.g, c.b].map { String(format: "%02x", Int((min(1, max(0, $0)) * 255).rounded())) }.joined() } as Any? ?? NSNull() }
    private func shown(_ s: LiveSlide?) -> Any {
        guard let s else { return NSNull() }
        let id = s.document.flatMap { catalog.id(path: $0.path) }
        return ["presentation": id as Any? ?? NSNull(), "name": s.document?.deletingPathExtension().lastPathComponent ?? "", "slide": s.cueID, "position": s.index, "total": s.total, "group": s.groupName,
                "text": Self.text(s.slide), "nextText": Self.text(s.next), "notes": RichText.parse(s.slide.notesRTF).string] as [String: Any]
    }
    func live() -> [String: Any] {
        let l = context.live
        func item(_ m: LiveMedia?) -> Any { m.map { ["id": $0.item.id.uuidString, "name": $0.item.name, "kind": $0.item.kind.rawValue] } as Any? ?? NSNull() }
        return ["slide": shown(l.slide), "announcement": shown(l.announcement), "media": item(l.media), "audio": item(l.audio),
                "layers": Dictionary(uniqueKeysWithValues: OutputLayer.allCases.filter { $0 != .mask }.map { ($0.rawValue, l.isActive($0)) }),
                "look": l.lookID?.uuidString as Any? ?? NSNull(), "messages": l.messages.map(\.id.uuidString), "props": l.props.map(\.uuidString), "stageMessage": l.stageMessage,
                "audienceOn": l.audienceEnabled, "stageOn": l.stageEnabled, "recording": l.isRecording,
                "current": context.documents.current.flatMap { catalog.id(path: $0.url.path) } as Any? ?? NSNull()]
    }
    func clock() -> [String: Any] {
        let l = context.live
        func transport(_ layer: OutputLayer) -> Any {
            guard let p = context.playback?.playback(layer) else { return NSNull() }
            return ["position": (p.position * 10).rounded() / 10, "duration": p.duration as Any? ?? NSNull(), "playing": p.isPlaying]
        }
        func seconds(_ d: Double?) -> Any { d.map { $0.rounded(.up) } as Any? ?? NSNull() }
        return ["timers": Dictionary(uniqueKeysWithValues: context.workspace.timers.items.map { ($0.id.uuidString, l.timerText[$0.id] ?? "") }),
                "timerColors": Dictionary(uniqueKeysWithValues: l.timerColor.map { ($0.key.uuidString, hex($0.value)) }),
                "videoRemaining": seconds(l.videoRemaining), "audioRemaining": seconds(l.audioRemaining), "timecode": l.timecode, "media": transport(.media), "audio": transport(.audio)]
    }
    private func playlist(_ p: Playlist) -> [String: Any] {
        ["id": p.id.uuidString, "name": p.name, "folder": p.folder as Any? ?? NSNull(), "items": p.items.map { i -> [String: Any] in
            var o: [String: Any] = ["id": i.id.uuidString, "name": i.name]
            switch i.content {
            case .header(let c): o["kind"] = "header"; o["color"] = hex(c)
            case .presentation(let path, _): o["kind"] = "presentation"; o["presentation"] = catalog.id(path: path) as Any? ?? NSNull()
            case .media: o["kind"] = "media"
            case .placeholder: o["kind"] = "placeholder"
            }
            return o
        }]
    }
    private func presentation(_ d: PresentationDocument, id: String) -> [String: Any] {
        let slides = d.content.sequence().enumerated().map { i, s -> [String: Any] in
            ["slide": s.cue.id, "position": i, "label": s.cue.name, "group": s.group.name, "color": hex(s.group.color), "text": Self.text(s.cue.slide), "enabled": s.cue.isEnabled,
             "version": s.cue.slide.map { Thumbnails.version(s.cue, $0) } ?? "", "media": s.cue.actions.contains { $0.isEnabled && $0.media != nil }]
        }
        let size = d.content.cues.lazy.compactMap(\.slide).first?.size ?? ProSize(1920, 1080)
        return ["id": id, "name": d.url.deletingPathExtension().lastPathComponent, "width": size.width, "height": size.height, "slides": slides]
    }
    private func controls() -> [String: Any] {
        let ws = context.workspace
        return ["timers": ws.timers.items.map { ["id": $0.id.uuidString, "name": $0.name] },
                "messages": ws.messages.items.map { ["id": $0.id.uuidString, "name": $0.name, "text": $0.template, "tokens": CommandText.tokens(in: $0.template)] as [String: Any] },
                "props": ws.props.items.map { ["id": $0.id.uuidString, "name": $0.name, "collection": $0.collection] },
                "macros": ws.macros.items.map { ["id": $0.id, "name": $0.name, "collection": $0.collection, "color": hex($0.color)] },
                "looks": ws.looks.items.map { ["id": $0.id.uuidString, "name": $0.name] },
                "clearGroups": ws.clearGroups.items.map { ["id": $0.id.uuidString, "name": $0.name] },
                "stageLayouts": ws.stageLayouts.items.map { ["id": $0.id.uuidString, "name": $0.name] },
                "media": ws.media.items.map { p in ["id": p.id.uuidString, "name": p.name, "audio": p.isAudio, "items": p.items.map { ["id": $0.id.uuidString, "name": $0.name, "kind": $0.kind.rawValue] }] as [String: Any] }]
    }
    private func thumbnail(_ d: PresentationDocument, cue id: String, _ r: HTTPRequest) async throws -> HTTPResponse {
        guard let cue = d.content.cue(id), let slide = cue.slide else { throw ActionError(status: 404, message: "There is no such slide") }
        let width = min(1280, max(80, Int(r.query["width"] ?? "") ?? 320)), tag = "\"\(Thumbnails.version(cue, slide))-\(width)\""
        let headers = [("ETag", tag), ("Cache-Control", "private, max-age=86400")]
        if r.header("if-none-match") == tag { return HTTPResponse(status: 304, headers: headers) }
        let media = cue.actions.lazy.filter(\.isEnabled).compactMap(\.media).compactMap { self.context.mediaItem($0) }.first { $0.kind == .image || $0.kind == .video }
        guard let jpeg = await thumbnails.jpeg(slide, background: media, width: width, key: tag) else { throw ActionError(status: 503, message: "The picture could not be drawn") }
        return HTTPResponse(status: 200, headers: headers + [("Content-Type", "image/jpeg")], body: jpeg)
    }
}

/// Small slide pictures over their background media, drawn off the main thread.
actor Thumbnails {
    private let cache: NSCache<NSString, NSData> = { let c = NSCache<NSString, NSData>(); c.totalCostLimit = 48 << 20; return c }()
    nonisolated static func version(_ cue: ProCue, _ slide: ProSlide) -> String {
        var h = Hasher64(); h.add(slide.raw.encoded())
        for a in cue.actions where a.isEnabled { if let u = a.media?.url { h.add(Data(u.absoluteString.utf8)) } }
        return String(h.value, radix: 36)
    }
    func jpeg(_ slide: ProSlide, background: MediaItem?, width: Int, key: String) async -> Data? {
        if let hit = cache.object(forKey: key as NSString) { return hit as Data }
        let size = CGSize(width: Double(width), height: (Double(width) * slide.size.height / max(1, slide.size.width)).rounded())
        guard let ctx = CGContext(data: nil, width: Int(size.width), height: max(1, Int(size.height)), bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue) else { return nil }
        ctx.setFillColor(.black); ctx.fill(CGRect(origin: .zero, size: size))
        if let b = background, let image = await picture(b, size) {
            let k = max(size.width / Double(image.width), size.height / Double(image.height)), w = Double(image.width) * k, h = Double(image.height) * k
            ctx.draw(image, in: CGRect(x: (size.width - w) / 2, y: (size.height - h) / 2, width: w, height: h))
        }
        if let i = SlideRenderer().image(slide, pixels: size) { ctx.draw(i, in: CGRect(origin: .zero, size: size)) }
        guard let done = ctx.makeImage(), let data = NSBitmapImageRep(cgImage: done).representation(using: .jpeg, properties: [.compressionFactor: 0.8]) else { return nil }
        cache.setObject(data as NSData, forKey: key as NSString, cost: data.count)
        return data
    }
    private func picture(_ m: MediaItem, _ size: CGSize) async -> CGImage? {
        let url = URL(fileURLWithPath: m.path)
        if m.kind == .image { return ImageCache.shared.image(url) }
        let g = AVAssetImageGenerator(asset: AVURLAsset(url: url)); g.appliesPreferredTrackTransform = true; g.maximumSize = CGSize(width: size.width * 2, height: size.height * 2)
        return try? await g.image(at: CMTime(seconds: max(m.inPoint, 0.5), preferredTimescale: 600)).image
    }
}
/// FNV-1a: the same number after a restart, unlike Swift's own hashes.
struct Hasher64 { private(set) var value: UInt64 = 0xcbf29ce484222325; mutating func add(_ d: Data) { for b in d { value = (value ^ UInt64(b)) &* 0x100000001b3 } } }
