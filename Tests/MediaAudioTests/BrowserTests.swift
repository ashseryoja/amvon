import AppKit
import ProFormat
import SwiftUI
import Testing
import Core
import Render
@testable import MediaAudio

@Suite struct Addresses {
    @Test func whatIsTyped() {
        let y = WebSearch.youtube, g = WebSearch.google; func a(_ s: String) -> String? { y.url(for: s)?.absoluteString }
        #expect(a("youtube.com/watch?v=abc") == "https://youtube.com/watch?v=abc"); #expect(a("  https://example.org/a b".replacingOccurrences(of: " b", with: "")) == "https://example.org/a")
        #expect(a("http://example.org") == "http://example.org"); #expect(a("localhost:3000/x") == "http://localhost:3000/x"); #expect(a("192.168.1.20:8080") == "http://192.168.1.20:8080")
        #expect(a("some words") == "https://www.youtube.com/results?search_query=some%20words"); #expect(a("word") == "https://www.youtube.com/results?search_query=word"); #expect(g.url(for: "1 + 1 = 2 & more")?.absoluteString == "https://www.google.com/search?q=1%20%2B%201%20%3D%202%20%26%20more")
        #expect(a("Part 1: the start")?.contains("search_query") == true); #expect(a("3.14")?.contains("search_query") == true)
        for s in ["", "   ", "file:///etc/hosts", "javascript:alert(1)", "https://"] { #expect(a(s) == nil, "\(s)") }
    }
}

/// Pages made on the spot, in windows outside the screen, filmed the way they reach the outputs.
@Suite(.serialized) @MainActor struct BrowserOnAir {
    let b = Bench()
    var browser: Browser { b.engine.browser }
    /// The panel of the main window, at a place inside it.
    final class Panel { let window: NSWindow, host = PagePanel.Host()
        @MainActor init(_ b: Browser) {
            window = NSWindow(contentRect: CGRect(x: -20000, y: -20000, width: 800, height: 600), styleMask: [.borderless], backing: .buffered, defer: false); window.isReleasedWhenClosed = false; window.backgroundColor = .green
            host.browser = b; host.frame = CGRect(x: 100, y: 50, width: 640, height: 360); window.orderFrontRegardless(); window.contentView?.addSubview(host)
        }
        @MainActor func leave() { host.removeFromSuperview(); host.browser?.detach(host) }
    }
    /// A blue page with a small red video deep inside boxes that would trap it.
    func page(_ name: String = "page.html", seconds: Double = 6, frame: Bool = false, attributes: String = "autoplay loop muted") async throws -> URL {
        let v = try await b.clip("clip-\(name).mov", seconds: seconds); let u = b.file(name)
        let inner = "<body style='margin:0;background:#0000ff'><div style='height:56px;background:#0000ff'></div><div style='position:relative;overflow-x:clip;width:320px;height:120px'><div style='position:absolute;width:100%;height:100%'><div style='position:relative;overflow:hidden;width:100%;height:100%;z-index:0;border-radius:12px'><div style='translate:9px;transform:scale(1);filter:opacity(1);-webkit-backdrop-filter:blur(1px);contain:paint'><video id=v src='\(v.lastPathComponent)' width=320 height=180 \(attributes)></video></div></div></div></div><p id=n>0</p><script>let n=0;setInterval(()=>{document.getElementById('n').textContent=++n},50)</script></body>"
        if frame { try inner.write(to: b.file("inner.html"), atomically: true, encoding: .utf8); try "<title>Outer</title><body style='margin:0;background:#0000ff'><div style='transform:scale(1)'><iframe src='inner.html' style='width:400px;height:300px;border:0'></iframe></div></body>".write(to: u, atomically: true, encoding: .utf8) }
        else { try ("<title>Test page</title>" + inner).write(to: u, atomically: true, encoding: .utf8) }
        return u
    }
    var seen: SurfaceFeed.Shown? { b.engine.session(Browser.id)?.feed.shown }
    func isRed(_ x: Double, _ y: Double) -> Bool { let c = colour(seen, x: x, y: y); return (c?.r ?? 0) > 0.7 && (c?.b ?? 1) < 0.3 }
    func isBlue(_ x: Double, _ y: Double) -> Bool { let c = colour(seen, x: x, y: y); return (c?.b ?? 0) > 0.7 && (c?.r ?? 1) < 0.3 }
    func opened(_ u: URL) async { browser.open(u); #expect(await soon { browser.hasVideo && browser.video?.isPaused == false }, "the video runs") }

    @Test(arguments: [false, true]) func aVideoFillsTheScreen(frame: Bool) async throws {
        let p = Panel(browser); await opened(try await page(frame: frame)); #expect(browser.web.superview === p.host && b.live.videoInput == nil && browser.air == .off)
        let bg = b.item(try await b.clip("bg.mov", seconds: 6)); b.bin([bg]); b.engine.play(bg); b.live.slide = LiveSlide(document: nil, cueID: "x", slide: .init(size: .init(1920, 1080)))
        browser.show(); #expect(await soon { browser.air == .on }); #expect(b.live.videoInput == Browser.id && b.live.slide == nil && b.live.media != nil, "it takes the place of the words, the background waits below")
        #expect(browser.isOnStage && browser.web.superview !== p.host); #expect(await soon { isRed(0.5, 0.5) && isRed(0.03, 0.03) && isRed(0.97, 0.97) }, "nothing of the page is left around it")
        #expect(b.engine.web.item != nil && b.engine.web.duration != nil && b.engine.web.isPlaying); #expect(b.live.videoRemaining != nil)
        b.engine.perform(.pause, on: .videoInput); #expect(await soon { b.engine.web.phase == .paused }); b.engine.perform(.seek(3), on: .videoInput); #expect(await soon { abs(b.engine.web.position - 3) < 0.1 }); b.engine.perform(.toggle, on: .videoInput); #expect(await soon { b.engine.web.isPlaying && b.engine.web.position > 3.2 })
        b.context.commands.run(.clear(.videoInput)); #expect(b.live.videoInput == nil && b.engine.web.item == nil); #expect(await soon { browser.air == .off && browser.web.superview === p.host }); #expect(b.engine.session(Browser.id) == nil && b.engine.picture?.phase == .playing)
        #expect(await soon { browser.video?.isPaused == true }, "it does not go on unheard"); #expect(await browser.web.evaluate("document.querySelectorAll('[data-amvon]').length") as? Int == 0, "the page is as it was")
    }
    /// To the light on a screen, over a background that goes on playing: this is what people and the preview see.
    @Test func overTheBackground() async throws {
        _ = Panel(browser); let bg = b.item(try await b.clip("bg.mov", seconds: 6, picture: { _ in .green })); b.bin([bg]); b.live.mediaTransition = .init(.dissolve, duration: 0.3)
        let size = CGSize(width: 192, height: 108), out = OutputCompositor(context: b.context, screenID: b.context.workspace.screens.items[0].id); out.resize(to: size, scale: 1); let frames = try #require(FrameRenderer(out.root, size: size))
        func seen(_ x: Double = 0.5, _ y: Double = 0.5) throws -> Make.Look { out.refresh(animated: true); return colour(try #require(frames.image(at: CACurrentMediaTime())), x: x, y: y) }
        func until(_ ok: (Make.Look) -> Bool, _ x: Double = 0.5) async throws -> Bool { for _ in 0..<50 { if ok(try seen(x)) { return true }; await pause(0.1) }; return false }
        b.engine.play(bg); #expect(try await until { $0.g > 0.5 && $0.r < 0.4 }, "background"); await opened(try await page())
        browser.show(); #expect(await soon { browser.air == .on }); #expect(try await until { $0.r > 0.7 && $0.g < 0.3 }, "the video hides the background"); #expect(b.live.media != nil && b.engine.picture?.phase == .playing)
        browser.wantsPage = true; #expect(try await until({ $0.b > 0.7 && $0.g < 0.3 }, 0.9), "the page too")
        b.live.slide = LiveSlide(document: nil, cueID: "x", slide: { var s = ProSlide(size: .init(1920, 1080)); s.background = .init(1, 1, 1); s.drawsBackground = true; return s }()); #expect(try await until { $0.r > 0.9 && $0.g > 0.9 && $0.b > 0.9 }, "slides stay above it"); b.live.slide = nil
        browser.takeOff(); #expect(try await until { $0.g > 0.5 && $0.r < 0.4 && $0.b < 0.4 }, "and the background is back")
    }
    @Test func thePageAsItIs() async throws {
        let p = Panel(browser); await opened(try await page()); browser.wantsPage = true; #expect(browser.next == .page)
        browser.show(); #expect(await soon { browser.air == .on }); #expect(browser.web.superview === p.host, "it stays under the hands of the operator"); #expect(await soon { isBlue(0.9, 0.5) && isRed(0.25, 0.25) }, "the page, and nothing of the green window")
        #expect(isBlue(0.01, 0.98) && isBlue(0.99, 0.98) && isBlue(0.99, 0.02)); #expect(b.engine.web.item?.name == "Test page" && b.engine.web.duration == nil)
        p.leave(); #expect(browser.web.window != nil && browser.web.window !== p.window && b.live.videoInput == Browser.id, "it goes on when the operator works elsewhere"); #expect(await soon { browser.web.window?.isVisible == true })
        await pause(0.8); #expect(isBlue(0.9, 0.5) && isRed(0.25, 0.25)); browser.wantsPage = false; #expect(await soon { browser.isOnStage && isRed(0.97, 0.97) }, "changed while people watch")
        _ = await browser.web.evaluate("document.querySelector('video').remove()"); #expect(await soon(9) { browser.air == .off }, "the site took it away"); #expect(await soon { browser.web.window?.isVisible != true })
    }
    @Test func itEndsByItself() async throws {
        _ = Panel(browser); let music = b.file("music.wav"); try Make.tone(music, seconds: 30); let m = b.item(music, .audio); b.engine.play(m); #expect(await soon { b.engine.sound?.phase == .playing })
        await opened(try await page(seconds: 2.5, attributes: "autoplay muted")); browser.show(); #expect(await soon { browser.air == .on }); #expect(await soon { b.engine.sound?.phase == .paused }, "music gives way to the video")
        #expect(await soon(8) { b.live.videoInput == nil }, "over"); #expect(await soon { browser.air == .off && b.engine.sound?.phase == .playing && b.engine.sound?.fadeLevel == 1 }, "and goes on")
    }
    @Test func aSiteMayStartOver() async throws {
        _ = Panel(browser); let u = try await page(); await opened(u); browser.show(); #expect(await soon { browser.air == .on }); #expect(await soon { isRed(0.97, 0.97) })
        browser.reload(); await pause(0.5); #expect(await soon { browser.hasVideo && isRed(0.97, 0.97) && b.engine.web.isPlaying }); #expect(browser.air == .on && browser.isOnStage && b.live.videoInput == Browser.id, "the same page again keeps its place")
        browser.open(try await page("other.html")); #expect(await soon { browser.air == .off && b.live.videoInput == nil }, "another page does not come up by itself")
        func same(_ a: String, _ b: String) -> Bool { Browser.isSame(URL(string: a)!, URL(string: b)!) }
        #expect(same("https://a.org/watch?v=1&t=5", "https://a.org/watch?v=1") && !same("https://a.org/watch?v=1", "https://a.org/watch?v=2") && !same("https://a.org/", "https://b.org/"))
    }
    @Test func otherThingsTakeOver() async throws {
        _ = Panel(browser); await opened(try await page()); let c = b.context.commands, d = try b.context.documents.create(named: "Song", in: b.context.workspace.libraries[0])
        browser.show(); #expect(await soon { browser.air == .on }); c.show(cue: d.content.cues[0].id, in: d); #expect(b.live.videoInput == nil && b.live.slide != nil, "a slide"); #expect(await soon { browser.air == .off })
        c.run(.videoInput(Browser.id)); #expect(await soon { browser.air == .on }, "by command"); let i = b.file("a.png"); Make.picture(i, .green); b.engine.play(b.item(i, .image)); #expect(b.live.videoInput == nil && b.live.media != nil, "media"); #expect(await soon { browser.air == .off })
        browser.open(URL(string: "http://localhost:59999/")!); #expect(await soon { browser.problem != nil }, "nobody answers there"); browser.show(); #expect(browser.air == .off); browser.open(try await page("again.html")); #expect(await soon { browser.problem == nil && browser.hasVideo })
        browser.close(); #expect(!browser.isOpen && browser.next == .page); browser.show(); #expect(browser.air == .off && b.context.ui.notices.current != nil)
    }
}
private extension PageView { func evaluate(_ s: String) async -> Any? { try? await evaluateJavaScript(s) } }
