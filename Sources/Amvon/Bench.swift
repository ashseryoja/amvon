import AppKit
import Core

/// `--bench`: scrolls the open presentation and steps through it, without a video and with one, and prints how long the main thread was busy at a time.
/// A stretch longer than 8 ms loses a frame on a 120 Hz display. Nobody sees the window, and outputs stay off. Use it with AMVON_WORKSPACE and AMVON_SILENT.
@MainActor final class Bench {
    private let context: AppContext, window: NSWindow
    private var stretches: [Double] = [], since = 0.0, observers: [CFRunLoopObserver] = [], link: CADisplayLink?, onFrame: (Double) -> Void = { _ in }
    init(_ c: AppContext, _ w: NSWindow) { context = c; window = w }

    func run() async {
        for (a, begins) in [(CFRunLoopActivity.afterWaiting, true), (.beforeWaiting, false)] {
            let o = CFRunLoopObserverCreateWithHandler(nil, a.rawValue, true, begins ? CFIndex.min : CFIndex.max) { [weak self] _, _ in
                MainActor.assumeIsolated { guard let self else { return }; let n = CACurrentMediaTime(); if begins { self.since = n } else if self.since > 0 { self.stretches.append(n - self.since); self.since = 0 } }
            }!
            CFRunLoopAddObserver(CFRunLoopGetMain(), o, .commonModes); observers.append(o)
        }
        link = window.displayLink(target: self, selector: #selector(fire)); link?.add(to: .main, forMode: .common)
        let videos = context.workspace.media.items.flatMap(\.items).filter { $0.kind == .video && FileManager.default.fileExists(atPath: $0.path) }
        let hd = videos.first { !$0.name.contains("4K") }, uhd = videos.first { $0.name.contains("4K") }
        // Files are looked through and thumbnails drawn once after the start.
        let start = CACurrentMediaTime()
        repeat { stretches = []; try? await Task.sleep(for: .seconds(1)) } while stretches.reduce(0, +) > 0.05 && CACurrentMediaTime() - start < 40
        print(String(format: "ready after %.0f s", CACurrentMediaTime() - start))
        await measure("still", 2) {}
        await scroll("scroll, first time"); await scroll("scroll again"); await step("slides")
        if let p = context.workspace.media.items.first(where: { $0.dj?.ending == .next && !$0.items.isEmpty }), context.commands.run(.playlist(p.id, .play)) {
            try? await Task.sleep(for: .seconds(1.5))
            await measure("music, still", 2) {}; await scroll("music, scroll"); context.commands.run(.clear(.audio)); try? await Task.sleep(for: .seconds(1.5))
        }
        for (n, v) in [("HD video", hd), ("4K video", uhd)] {
            guard let v else { continue }
            context.commands.run(.media(v)); try? await Task.sleep(for: .seconds(1.5))
            await measure("\(n), still", 2) {}
            await scroll("\(n), scroll"); await step("\(n), slides")
        }
        context.commands.run(.clearAll); NSApp.terminate(nil)
    }
    @objc private func fire(_ l: CADisplayLink) { onFrame(l.timestamp) }

    private func measure(_ name: String, _ seconds: Double, _ begin: () -> Void) async {
        begin(); stretches = []
        let t = CACurrentMediaTime(), used = Self.processor()
        try? await Task.sleep(for: .seconds(seconds))
        onFrame = { _ in }
        let wall = CACurrentMediaTime() - t, cpu = Self.processor() - used, s = stretches.sorted()
        func over(_ ms: Double) -> Int { s.filter { $0 > ms / 1000 }.count }
        print(name.padding(toLength: 22, withPad: " ", startingAt: 0), String(format: "main %3.0f%%  cpu %3.0f%%  over 8 ms %4d  16 ms %3d  33 ms %3d  longest %4.0f ms", s.reduce(0, +) / wall * 100, cpu / wall * 100, over(8.3), over(16.7), over(33), (s.last ?? 0) * 1000)); fflush(stdout)
    }
    private static func processor() -> Double {
        var u = rusage(); getrusage(RUSAGE_SELF, &u)
        let whole = Double(u.ru_utime.tv_sec + u.ru_stime.tv_sec), part = Double(u.ru_utime.tv_usec + u.ru_stime.tv_usec)
        return whole + part / 1_000_000
    }
    /// The board of slides: the largest scrolling area of the window.
    private var board: NSScrollView? {
        func all(_ v: NSView) -> [NSScrollView] { ((v as? NSScrollView).map { [$0] } ?? []) + v.subviews.flatMap(all) }
        return window.contentView.map(all)?.max { $0.frame.width * $0.frame.height < $1.frame.width * $1.frame.height }
    }
    private func scroll(_ name: String) async {
        guard let s = board, let d = s.documentView else { print("no slides to scroll"); return }
        // From the top: getting there from the slide on air would draw a whole screen of slides in the first frame.
        s.contentView.scroll(to: .zero); s.reflectScrolledClipView(s.contentView); try? await Task.sleep(for: .seconds(0.5))
        var from: Double?
        await measure(name, 4) {
            onFrame = { t in
                // Down and up again at about two rows a second.
                let begin = from ?? t; from = begin
                let room = max(0, d.frame.height - s.contentView.bounds.height), way = (t - begin) * 1400, k = way.truncatingRemainder(dividingBy: max(1, 2 * room))
                s.contentView.scroll(to: CGPoint(x: 0, y: k < room ? k : 2 * room - k)); s.reflectScrolledClipView(s.contentView)
            }
        }
    }
    private func step(_ name: String) async {
        var last = 0.0
        await measure(name, 4) { onFrame = { [context] t in if t - last > 0.4 { last = t; context.commands.run(.nextSlide) } } }
    }
}
