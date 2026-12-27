import AppKit
import Combine
import Core
import ScreenCaptureKit
import WebKit

/// One web page inside the app. The operator works with it in the main window; on air it is a video input like any camera, so transitions, looks, clearing and recording need to know nothing about it.
/// Nobody hears or sees anything of it before that.
@MainActor final class Browser: NSObject, ObservableObject {
    static let id = UUID(uuidString: "7B0C5A52-0C5E-4B0B-9C38-4B1E6A3D9E11")!, path = "amvon.browser"
    /// The video alone, filling the screen, or the page as the operator sees it.
    enum Kind { case video, page }
    enum Air: Equatable { case off, starting, on, leaving }

    @Published private(set) var address: URL?
    @Published private(set) var title = ""
    @Published private(set) var progress = 0.0
    @Published private(set) var isLoading = false
    @Published private(set) var canGoBack = false
    @Published private(set) var canGoForward = false
    /// Why the last page did not open.
    @Published private(set) var problem: String?
    @Published private(set) var isOpen = false
    @Published private(set) var hasVideo = false
    @Published private(set) var volume = 1.0
    @Published private(set) var air = Air.off
    /// What is on air, or was last.
    @Published private(set) var kind = Kind.page
    /// The operator listens before the page is on air.
    @Published var listens = false { didSet { applySound() } }
    /// Show the whole page even when it has a video.
    @Published var wantsPage = false { didSet { if wantsPage != oldValue { choiceChanged() } } }
    let focusAddress = PassthroughSubject<Void, Never>()

    private unowned let engine: MediaEngine
    private let world = WKContentWorld.world(name: "amvon")
    private var reports: [String: (report: PageScript.Report, frame: WKFrameInfo)] = [:]
    private var watch: [NSKeyValueObservation] = [], bag: Set<AnyCancellable> = []
    private weak var panel: PagePanel.Host?
    private var filming: AnyObject?, filmed = 0, music: MediaPlayback?, refilm: Task<Void, Never>?
    /// WebKit starts with the first page, not with the app.
    private var isWeb = false
    init(_ e: MediaEngine) {
        engine = e
        super.init()
        e.context.live.$videoInput.dropFirst().sink { [weak self] id in if let self, id != Self.id, self.air == .on { self.leave() } }.store(in: &bag)
        for n in [NSApplication.didHideNotification, NSApplication.didUnhideNotification, NSWindow.didMiniaturizeNotification, NSWindow.didDeminiaturizeNotification, NSWindow.willCloseNotification] {
            NotificationCenter.default.publisher(for: n).receive(on: DispatchQueue.main).sink { [weak self] _ in MainActor.assumeIsolated { if let self, self.isWeb { self.place() } } }.store(in: &bag)
        }
    }
    static var item: MediaItem { var i = MediaItem(name: "Browser", path: path, kind: .input); i.id = id; i.scaling = .fit; return i }

    // MARK: The page
    private(set) lazy var web: PageView = {
        isWeb = true
        let c = WKWebViewConfiguration()
        // Sign-ins and cookies stay between launches of the app itself. Checks and tests leave nothing behind.
        c.websiteDataStore = Bundle.main.bundleIdentifier == "local.amvon.app" && !engine.isSilent ? .default() : .nonPersistent()
        c.applicationNameForUserAgent = Self.agent
        c.mediaTypesRequiringUserActionForPlayback = []
        c.preferences.javaScriptCanOpenWindowsAutomatically = false
        c.userContentController.addUserScript(WKUserScript(source: PageScript.source, injectionTime: .atDocumentStart, forMainFrameOnly: false, in: world))
        c.userContentController.add(Relay(self), contentWorld: world, name: PageScript.handler)
        let w = PageView(frame: CGRect(x: 0, y: 0, width: 960, height: 540), configuration: c)
        w.browser = self; w.navigationDelegate = self; w.uiDelegate = self
        w.allowsBackForwardNavigationGestures = true; w.allowsMagnification = true; w.autoresizingMask = [.width, .height]
        w.underPageBackgroundColor = .black
        watch = [
            w.observe(\.url) { [weak self] w, _ in MainActor.assumeIsolated { self?.address = w.url } },
            w.observe(\.title) { [weak self] w, _ in MainActor.assumeIsolated { self?.title = w.title ?? ""; self?.report() } },
            w.observe(\.isLoading) { [weak self] w, _ in MainActor.assumeIsolated { self?.isLoading = w.isLoading } },
            w.observe(\.estimatedProgress) { [weak self] w, _ in MainActor.assumeIsolated { self?.progress = w.estimatedProgress } },
            w.observe(\.canGoBack) { [weak self] w, _ in MainActor.assumeIsolated { self?.canGoBack = w.canGoBack } },
            w.observe(\.canGoForward) { [weak self] w, _ in MainActor.assumeIsolated { self?.canGoForward = w.canGoForward } },
        ]
        // WebKit lets a page sleep once its window is covered. People may be watching it on another screen.
        if w.responds(to: Selector(("_setWindowOcclusionDetectionEnabled:"))) { w.setValue(false, forKey: "windowOcclusionDetectionEnabled") }
        mute(true, on: w)
        return w
    }()
    /// Sites offer their full versions, and Google its sign-in, only to browsers they know. This is the engine of Safari.
    private static let agent = "Version/\((NSDictionary(contentsOfFile: "/Applications/Safari.app/Contents/Info.plist")?["CFBundleShortVersionString"] as? String) ?? "18.0") Safari/605.1.15"

    /// Takes what was typed: an address opens, words are searched for. False when it is neither.
    @discardableResult func go(_ text: String) -> Bool { guard let u = engine.settings.value.webSearch.url(for: text) else { return false }; open(u); return true }
    func open(_ u: URL) { problem = nil; isOpen = true; if u.isFileURL { web.loadFileURL(u, allowingReadAccessTo: u.deletingLastPathComponent()) } else { web.load(URLRequest(url: u)) }; place() }
    func back() { problem = nil; web.goBack() }
    func forward() { problem = nil; web.goForward() }
    func reload() { problem = nil; if web.url == nil, let u = address { web.load(URLRequest(url: u)) } else { web.reload() } }
    func stopLoading() { web.stopLoading() }
    /// Back to the empty start: nothing goes on loading or playing.
    func close() { if air != .off { takeOff() }; isOpen = false; problem = nil; reports = [:]; videoChanged(); if isWeb { web.load(URLRequest(url: URL(string: "about:blank")!)) } }
    func zoom(_ d: Int) { web.pageZoom = d == 0 ? 1 : min(3, max(0.5, web.pageZoom * (d > 0 ? 1.15 : 1 / 1.15))) }
    func openOutside() { if let address { NSWorkspace.shared.open(address) } }
    func copyAddress() { if let address { NSPasteboard.general.clearContents(); NSPasteboard.general.setString(address.absoluteString, forType: .string) } }
    func forgetEverything() {
        close()
        web.configuration.websiteDataStore.removeData(ofTypes: WKWebsiteDataStore.allWebsiteDataTypes(), modifiedSince: .distantPast) { [weak self] in self?.engine.post("Cookies, sign-ins and stored pages were removed.", error: false) }
    }

    // MARK: Its video
    /// The video that counts: the largest one that runs, in whichever frame it is.
    fileprivate var main: (report: PageScript.Report, frame: WKFrameInfo)? { reports.values.max { $0.report.area * ($0.report.isPaused ? 1 : 4) < $1.report.area * ($1.report.isPaused ? 1 : 4) } }
    /// While it is alone on the screen it stays the one, whatever else the page starts.
    fileprivate var chosen: String?
    /// The page it came from.
    fileprivate var shownPage: URL?
    private var current: (report: PageScript.Report, frame: WKFrameInfo)? { chosen.flatMap { reports[$0] } ?? main }
    var video: PageScript.Report? { current?.report }
    fileprivate func received(_ m: WKScriptMessage) {
        guard let d = m.body as? [String: Any], let id = d["id"] as? String else { return }
        reports[id] = PageScript.Report(m.body).map { ($0, m.frameInfo) }
        videoChanged()
    }
    private func videoChanged() {
        let v = video
        if hasVideo != (v != nil) { hasVideo = v != nil }
        if let v, abs(volume - v.volume) > 0.001 { volume = v.volume }
        report()
        guard air == .on, kind == .video else { return }
        // The site removed it and shows nothing new: a black screen helps nobody.
        if v == nil { DispatchQueue.main.asyncAfter(deadline: .now() + 7) { [weak self] in if let self, self.air == .on, self.kind == .video, self.video == nil { self.takeOff() } } }
        if let v, v.hasEnded, !v.isAd {
            // Lists go on by themselves within a moment. What still stands then is over: the screen goes back to what was there before.
            let id = v.id
            DispatchQueue.main.asyncAfter(deadline: .now() + 1.2) { [weak self] in if let self, self.air == .on, self.kind == .video, let v = self.video, v.id == id, v.hasEnded, !v.isAd { self.takeOff() } }
        }
    }
    @discardableResult fileprivate func call(_ body: String, _ arguments: [String: Any] = [:], in frame: WKFrameInfo? = nil) async -> Any? {
        guard isWeb else { return nil }
        return try? await web.callAsyncJavaScript("return window.amvon && await window.amvon." + body, arguments: arguments, in: frame ?? current?.frame, contentWorld: world)
    }
    private func tell(_ body: String, _ arguments: [String: Any] = [:]) { Task { await call(body, arguments) } }
    func setVolume(_ v: Double) { volume = v; tell("volume(v)", ["v": v]) }
    @discardableResult func perform(_ a: PlaybackAction) -> Bool {
        guard let v = video, air != .off, kind == .video else { return false }
        switch a {
        case .play: tell("play()"); case .pause: tell("pause()"); case .toggle: tell(v.isPaused ? "play()" : "pause()")
        case .seek(let t): guard t.isFinite, v.duration > 0 else { return false }; tell("seek(t)", ["t": min(max(0, t), max(0, v.duration - 0.05))])
        case .skip(let d): guard d.isFinite, v.duration > 0 else { return false }; tell("seek(t)", ["t": min(max(0, v.position + d), max(0, v.duration - 0.05))])
        }
        return true
    }
    /// Seconds left of the video on air, for the stage.
    var remaining: Double? { guard air == .on, kind == .video, let v = video, v.duration > 0 else { return nil }; return max(0, v.duration - v.position) }
    /// Tells the transport panel.
    private func report() {
        let lane = engine.web, on = air == .on || air == .starting
        guard on else { if lane.item != nil { lane.item = nil; lane.duration = nil; engine.webChanged() }; return }
        var i = Self.item; if !title.isEmpty { i.name = title }; i.playback = .stop
        if lane.item != i { lane.item = i }
        let v = kind == .video ? video : nil, length = v.flatMap { $0.duration > 0 ? $0.duration : nil }
        if lane.duration != length { lane.duration = length }
        let phase: MediaPlayback.Phase = v?.isPaused == false ? .playing : .paused
        if lane.phase != phase { lane.phase = phase }
        if lane.end != length ?? 0 { lane.end = length ?? 0 }
        if let v, lane.position != v.position { lane.position = v.position }
        engine.webChanged()
    }

    // MARK: On air
    /// What people would see now.
    var next: Kind { hasVideo && !wantsPage ? .video : .page }
    /// Puts the page on the outputs. The picture is ready first, so nothing flashes.
    func show() {
        guard air == .off else { return }
        guard isOpen, problem == nil else { return engine.post("Open a page in the browser first.") }
        guard #available(macOS 14.4, *) else { return engine.post("Showing web pages needs macOS 14.4 or later.") }
        if video?.isLocked == true { engine.post("This site protects its video against copying, so the picture may stay black on the screens.") }
        air = .starting; kind = next
        // A video that comes up later does not push the page aside while people read it.
        if kind == .page { wantsPage = true }
        Task {
            engine.hold(input: Self.id)
            defer { engine.release(input: Self.id) }
            await arrange()
            guard air == .starting else { return }
            guard await film(), air == .starting else { if air == .starting { end(); engine.post("The page could not be shown.") }; return }
            air = .on; shownPage = web.url; applySound()
            let live = engine.context.live
            live.slide = nil; live.videoInput = Self.id
            if kind == .video { pauseMusic(); await call("start()") }
            report()
        }
    }
    func takeOff() {
        if air == .starting { end() } else if engine.context.live.videoInput == Self.id { engine.context.live.videoInput = nil }
    }
    func toggle() { air == .off ? show() : takeOff() }
    private func choiceChanged() {
        guard air == .on, kind != next else { return }
        let to = next
        Task { kind = to; await arrange(); _ = await film(); if to == .video { pauseMusic() }; report() }
    }
    /// The outputs let go of it. Picture and sound fade together, then the page is the operator's again.
    private func leave() {
        air = .leaving; report()
        let d = engine.pictureFade
        resumeMusic()
        Task {
            await call("hush(s)", ["s": max(0.1, d)])
            try? await Task.sleep(nanoseconds: UInt64(0.3 * 1e9))
            if air == .leaving { end() }
        }
    }
    private func end() {
        (filming as? Stoppable)?.stop(); filming = nil; refilm?.cancel()
        air = .off; wantsPage = false; applySound(); report()
        Task { await arrange() }
    }
    /// Video alone or not, and in the right window.
    private func arrange() async {
        if air != .off, kind == .video {
            // Sites start over right after they open now and then. The video is back in a moment.
            for _ in 0..<30 {
                if chosen == nil || reports[chosen!] == nil { chosen = main?.report.id }
                if chosen != nil, await call("fill(true)") as? Bool == true { break }
                chosen = nil; guard air == .starting else { break }
                try? await Task.sleep(nanoseconds: 100_000_000)
            }
            if chosen == nil { kind = .page; wantsPage = true }
        } else if chosen != nil { await call("fill(false)"); chosen = nil }
        place()
    }

    // MARK: Sound
    /// Fades music out while a web video speaks, and lets it go on from there afterwards.
    private func pauseMusic() {
        guard let s = engine.sound, s.isPlaying, music == nil else { return }
        music = s; s.fade(to: 0, over: 1) { [weak s] in s?.pause(); s?.fade(to: 1, over: 0) }
    }
    private func resumeMusic() {
        defer { music = nil }
        guard let s = music, engine.sound === s else { return }
        if s.isPlaying { s.fade(to: 1, over: 1) } else { s.fade(from: 0, to: 1, over: 1); s.play() }
    }
    private func applySound() { if isWeb { mute(engine.isSilent || !(listens || air == .on || air == .leaving), on: web) } }
    /// WebKit can silence a page as a whole, but has no public name for it. Without it the page's own switches are used.
    private func mute(_ on: Bool, on w: WKWebView) {
        let s = Selector(("_setPageMuted:"))
        guard w.responds(to: s), let m = w.method(for: s) else { if isWeb { tell("quiet(on)", ["on": on]) }; return }
        typealias Call = @convention(c) (AnyObject, Selector, UInt) -> Void
        unsafeBitCast(m, to: Call.self)(w, s, on ? 1 : 0)
    }

    // MARK: Where the page is
    /// An own window far outside the screens. A video on air plays here in full size, and a page goes on here when the operator works elsewhere.
    private lazy var stage: NSWindow = {
        let w = NSWindow(contentRect: CGRect(x: -32000, y: -32000, width: 960, height: 540), styleMask: [.borderless], backing: .buffered, defer: false)
        w.isReleasedWhenClosed = false; w.hasShadow = false; w.ignoresMouseEvents = true; w.isExcludedFromWindowsMenu = true; w.canHide = false; w.backgroundColor = .black
        w.level = NSWindow.Level(rawValue: Int(CGWindowLevelForKey(.minimumWindow))); w.collectionBehavior = [.transient, .ignoresCycle, .canJoinAllSpaces]
        return w
    }()
    var isOnStage: Bool { air != .off && kind == .video }
    func attach(_ p: PagePanel.Host) { panel = p; if isOpen { place() } }
    func detach(_ p: PagePanel.Host) { if panel === p { panel = nil; if isWeb { place() } } }
    /// The visible size changed: what is filmed follows a moment later.
    func resized() { if air == .on, kind == .page { filmSoon() } }
    private var lastSize = CGSize(width: 960, height: 540)
    private func place() {
        guard isOpen || isWeb else { return }
        let visible = panel.flatMap { p in p.window.map { $0.isVisible && !$0.isMiniaturized && !NSApp.isHidden } ?? false ? p : nil }
        let before = web.window
        if let p = visible, !isOnStage {
            if web.superview !== p { web.removeFromSuperview(); web.frame = p.bounds; p.addSubview(web) }
            lastSize = p.bounds.size
            if stage.isVisible { stage.orderOut(nil) }
        } else {
            let scale = max(1, stage.backingScaleFactor), size = isOnStage ? CGSize(width: 1920 / scale, height: 1080 / scale) : lastSize
            stage.setContentSize(size); stage.setFrameOrigin(CGPoint(x: -32000, y: -32000))
            if web.superview !== stage.contentView { web.removeFromSuperview(); stage.contentView?.addSubview(web) }
            web.frame = CGRect(origin: .zero, size: size)
            if air == .off { stage.orderOut(nil) } else if !stage.isVisible { stage.orderFrontRegardless() }
        }
        web.setAllMediaPlaybackSuspended(air == .off && visible == nil)
        if air == .on, web.window !== before { filmSoon() }
    }

    // MARK: Filming
    private var feed: SurfaceFeed? { engine.session(Self.id)?.feed }
    private func filmSoon() {
        refilm?.cancel()
        refilm = Task {
            for wait in [0.2, 0.8] {
                try? await Task.sleep(nanoseconds: UInt64(wait * 1e9))
                guard !Task.isCancelled, air == .on else { return }
                if await film() { return }
            }
            // Better the background than a picture that stands still. Somebody else may have started a newer attempt.
            if !Task.isCancelled, air == .on { takeOff(); engine.post("The page could not be shown any longer.") }
        }
    }
    /// True when the first picture is there.
    private func film() async -> Bool {
        guard #available(macOS 14.4, *) else { return false }
        (filming as? Stoppable)?.stop(); filming = nil
        // The page needs a moment to draw itself at its new place.
        try? await Task.sleep(nanoseconds: 180_000_000)
        guard let w = web.window, air != .off else { return false }
        var area: CGRect?, pixels = CGSize(width: 1920, height: 1080)
        if w !== stage || kind == .page {
            let r = web.convert(web.bounds, to: nil), whole = w.frame.size
            guard r.width > 10, r.height > 10 else { return false }
            if w !== stage { area = CGRect(x: r.minX, y: whole.height - r.maxY, width: r.width, height: r.height) }
            let k = min(w.backingScaleFactor, 1920 / r.width, 1080 / r.height); pixels = CGSize(width: r.width * k, height: r.height * k)
        }
        let first = filmed, token = NSObject(); var box: WindowCapture?
        let c = WindowCapture { [weak self] b in
            nonisolated(unsafe) let b = b
            DispatchQueue.main.async { MainActor.assumeIsolated { guard let self, self.token === token else { return }; self.filmed += 1; self.feed?.push(.buffer(b)) } }
        } onStop: { [weak self] e in
            // The menu bar of macOS has a button for it.
            let wanted = (e as NSError).code == SCStreamError.Code.userStopped.rawValue
            DispatchQueue.main.async { MainActor.assumeIsolated { guard let self, self.token === token, self.air == .on else { return }; if wanted { self.takeOff() } else { self.filmSoon() } } }
        }
        box = c; self.token = token; filming = box
        do { try await c.start(w, area: area, pixels: pixels) } catch { return false }
        for _ in 0..<100 { if filmed > first { return true }; if self.token !== token { return false }; try? await Task.sleep(nanoseconds: 20_000_000) }
        return false
    }
    private var token: NSObject?
}
protocol Stoppable { func stop() }
@available(macOS 14.4, *) extension WindowCapture: Stoppable {}

/// WebKit keeps message receivers forever, so it gets one that does not hold the browser.
private final class Relay: NSObject, WKScriptMessageHandler {
    weak var browser: Browser?
    init(_ b: Browser) { browser = b }
    func userContentController(_ c: WKUserContentController, didReceive m: WKScriptMessage) { browser?.received(m) }
}

extension Browser: WKNavigationDelegate, WKUIDelegate {
    func webView(_ w: WKWebView, decidePolicyFor a: WKNavigationAction, decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
        guard let s = a.request.url?.scheme?.lowercased(), ["http", "https", "about", "blob", "data"].contains(s) || (s == "file" && w.url?.isFileURL != false && engine.isSilent) else { return decisionHandler(.cancel) }
        if a.shouldPerformDownload { decisionHandler(.cancel); return cannotSave() }
        decisionHandler(.allow)
    }
    func webView(_ w: WKWebView, decidePolicyFor r: WKNavigationResponse, decisionHandler: @escaping (WKNavigationResponsePolicy) -> Void) {
        if r.canShowMIMEType { return decisionHandler(.allow) }
        decisionHandler(.cancel); cannotSave()
    }
    private func cannotSave() { engine.post("Files are not saved here. Open the page in your own browser to download it.", error: false, button: "Open there") { [weak self] in self?.openOutside() } }
    func webView(_ w: WKWebView, didCommit n: WKNavigation!) {
        let last = shownPage
        reports = [:]; chosen = nil; problem = nil; videoChanged()
        guard air == .on, kind == .video else { return }
        // The video on the screen is gone with its page. When the site only started the same page again, it is back in a moment.
        guard let u = w.url, Self.isSame(u, last) else { return takeOff() }
        Task {
            for _ in 0..<60 {
                guard air == .on, kind == .video else { return }
                if let id = main?.report.id { chosen = id; if await call("fill(true)") as? Bool == true { await call("start()"); return }; chosen = nil }
                try? await Task.sleep(nanoseconds: 100_000_000)
            }
            if air == .on, chosen == nil { takeOff() }
        }
    }
    static func isSame(_ a: URL, _ b: URL?) -> Bool {
        func video(_ u: URL?) -> String? { u.flatMap { URLComponents(url: $0, resolvingAgainstBaseURL: false) }?.queryItems?.first { $0.name == "v" }?.value }
        return a.host == b?.host && a.path == b?.path && video(a) == video(b)
    }
    func webView(_ w: WKWebView, didFail n: WKNavigation!, withError e: Error) { failed(e) }
    func webView(_ w: WKWebView, didFailProvisionalNavigation n: WKNavigation!, withError e: Error) { failed(e) }
    private func failed(_ e: Error) {
        let n = e as NSError
        // Going somewhere else before a page is there is no failure, nor is a link that turned out to be a file.
        guard n.code != NSURLErrorCancelled, !(n.domain == "WebKitErrorDomain" && n.code == 102) else { return }
        if let u = n.userInfo[NSURLErrorFailingURLErrorKey] as? URL { address = u }
        problem = e.localizedDescription
    }
    func webViewWebContentProcessDidTerminate(_ w: WKWebView) { reports = [:]; videoChanged(); if air != .off { takeOff() }; w.reload() }
    /// Links meant for a new window open here.
    func webView(_ w: WKWebView, createWebViewWith c: WKWebViewConfiguration, for a: WKNavigationAction, windowFeatures f: WKWindowFeatures) -> WKWebView? { if a.request.url != nil { w.load(a.request) }; return nil }

    private func ask(_ f: WKFrameInfo, _ text: String, cancel: Bool, field: String? = nil, _ done: @escaping (Bool, String) -> Void) {
        guard let w = panel?.window, air == .off || !isOnStage else { return done(false, "") }
        let a = NSAlert(); a.messageText = f.request.url?.host.map { "“\($0)” says" } ?? "The page says"; a.informativeText = String(text.prefix(1000)); a.addButton(withTitle: "OK")
        if cancel { a.addButton(withTitle: "Cancel") }
        let t = field.map { s in let t = NSTextField(string: s); t.frame = CGRect(x: 0, y: 0, width: 260, height: 24); return t }; a.accessoryView = t
        a.beginSheetModal(for: w) { r in done(r == .alertFirstButtonReturn, t?.stringValue ?? "") }
    }
    func webView(_ w: WKWebView, runJavaScriptAlertPanelWithMessage m: String, initiatedByFrame f: WKFrameInfo, completionHandler: @escaping () -> Void) { ask(f, m, cancel: false) { _, _ in completionHandler() } }
    func webView(_ w: WKWebView, runJavaScriptConfirmPanelWithMessage m: String, initiatedByFrame f: WKFrameInfo, completionHandler: @escaping (Bool) -> Void) { ask(f, m, cancel: true) { ok, _ in completionHandler(ok) } }
    func webView(_ w: WKWebView, runJavaScriptTextInputPanelWithPrompt p: String, defaultText d: String?, initiatedByFrame f: WKFrameInfo, completionHandler: @escaping (String?) -> Void) { ask(f, p, cancel: true, field: d ?? "") { ok, s in completionHandler(ok ? s : nil) } }
    func webView(_ w: WKWebView, runOpenPanelWith p: WKOpenPanelParameters, initiatedByFrame f: WKFrameInfo, completionHandler: @escaping ([URL]?) -> Void) {
        guard let window = panel?.window else { return completionHandler(nil) }
        let o = NSOpenPanel(); o.allowsMultipleSelection = p.allowsMultipleSelection; o.canChooseDirectories = p.allowsDirectories; o.canChooseFiles = true
        o.beginSheetModal(for: window) { completionHandler($0 == .OK ? o.urls : nil) }
    }
}

/// The page itself, with the keys every browser has.
final class PageView: WKWebView {
    weak var browser: Browser?
    override func performKeyEquivalent(with e: NSEvent) -> Bool {
        guard let b = browser, window?.isKeyWindow == true, !isHiddenOrHasHiddenAncestor, superview is PagePanel.Host, e.modifierFlags.intersection([.command, .control, .option]) == .command else { return super.performKeyEquivalent(with: e) }
        switch e.keyCode { // by position, so they work with every keyboard layout
        case 37: b.focusAddress.send(); return true                            // L
        case 15: b.reload(); return true                                       // R
        case 33: b.back(); return true                                         // [
        case 30: b.forward(); return true                                      // ]
        case 24, 69: b.zoom(1); return true; case 27, 78: b.zoom(-1); return true; case 29: b.zoom(0); return true // + - 0
        default: return super.performKeyEquivalent(with: e)
        }
    }
}
