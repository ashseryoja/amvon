import Foundation

/// Runs in every frame of a page, in a world of its own that the page cannot see. Finds the main video, reports how it runs, and shows it alone.
enum PageScript {
    static let handler = "amvon"
    static let source = #"""
    (() => {
      if (window.amvon) return;
      const KEY = '__KEY__', id = Math.random().toString(36).slice(2), MARK = 'data-amvon';
      const send = m => { try { webkit.messageHandlers.amvon.postMessage(m) } catch (e) {} };
      let video = null, alone = null, sheet = null, last = '';
      const area = v => { const r = v.getBoundingClientRect(); return Math.max(0, r.width) * Math.max(0, r.height) };
      // The largest one counts, and one that runs before one that waits.
      const best = () => {
        let b = null, a = 19999;
        for (const v of document.querySelectorAll('video')) { if (!v.currentSrc && !v.srcObject) continue; const s = area(v) * (v.paused ? 1 : 4); if (s > a) { a = s; b = v } }
        return b;
      };
      const css = `
        html[${MARK}] *, html[${MARK}] *::before, html[${MARK}] *::after { visibility: hidden !important }
        html[${MARK}] [${MARK}="way"] { overflow: visible !important; transform: none !important; translate: none !important; scale: none !important; rotate: none !important; filter: none !important; backdrop-filter: none !important; -webkit-backdrop-filter: none !important; perspective: none !important; contain: none !important; will-change: auto !important;
          container-type: normal !important; content-visibility: visible !important; clip-path: none !important; clip: auto !important; mask: none !important; -webkit-mask-box-image: none !important; border-radius: 0 !important; opacity: 1 !important; animation: none !important; transition: none !important }
        html[${MARK}] .html5-video-player[${MARK}="way"] { position: fixed !important; inset: 0 !important; width: 100vw !important; height: 100vh !important }
        html[${MARK}], html[${MARK}] body[${MARK}] { background: #000 !important; overflow: hidden !important }
        html[${MARK}] [${MARK}="on"] { visibility: visible !important; position: fixed !important; inset: 0 !important; width: 100vw !important; height: 100vh !important; min-width: 0 !important; min-height: 0 !important;
          max-width: none !important; max-height: none !important; margin: 0 !important; padding: 0 !important; border: 0 !important; border-radius: 0 !important; transform: none !important; translate: none !important; scale: none !important; rotate: none !important; opacity: 1 !important;
          object-fit: contain !important; background: #000 !important; z-index: 2147483647 !important; clip-path: none !important; mask: none !important; filter: none !important; transition: none !important; animation: none !important }`;
      const clear = () => { for (const e of document.querySelectorAll(`[${MARK}]`)) e.removeAttribute(MARK) };
      // YouTube sends a sharper picture when its player says it is large.
      const sized = () => dispatchEvent(new Event('resize'));
      // Sites change their own pages all the time, so this is repeated while the video is alone.
      const mark = e => {
        if (!sheet) { sheet = new CSSStyleSheet(); sheet.replaceSync(css) }
        if (!document.adoptedStyleSheets.includes(sheet)) document.adoptedStyleSheets = [...document.adoptedStyleSheets, sheet];
        if (alone !== e) { clear(); alone = e }
        if (e.getAttribute(MARK) !== 'on') e.setAttribute(MARK, 'on');
        for (let p = e.parentElement; p; p = p.parentElement) if (!p.hasAttribute(MARK)) p.setAttribute(MARK, 'way');
      };
      const unmark = () => { alone = null; clear(); if (sheet) document.adoptedStyleSheets = document.adoptedStyleSheets.filter(s => s !== sheet) };
      // A video inside a frame fills the page only when the frame does too.
      const up = on => { if (parent !== window) parent.postMessage({ amvon: KEY, on }, '*') };
      addEventListener('message', e => {
        if (!e.data || e.data.amvon !== KEY) return;
        for (const f of document.querySelectorAll('iframe')) if (f.contentWindow === e.source) { if (e.data.on) mark(f); else unmark(); up(e.data.on) }
      });
      const look = () => {
        if (alone && alone.isConnected) { mark(alone) } else if (alone) { const v = best(); if (v) mark(v) }
        video = alone && alone.tagName === 'VIDEO' && alone.isConnected ? alone : best();
        const v = video, m = v ? { id, has: true, area: area(v), t: v.currentTime, d: isFinite(v.duration) ? v.duration : 0, paused: v.paused, ended: v.ended, volume: v.volume,
          ad: !!document.querySelector('.ad-showing, .ad-interrupting'), locked: !!v.mediaKeys } : { id, has: false };
        const s = JSON.stringify(m); if (s !== last) { last = s; send(m) }
      };
      setInterval(look, 250);
      addEventListener('pagehide', () => send({ id, has: false }));
      window.amvon = {
        fill(on) { if (on) { video = best(); if (!video) return false; mark(video) } else unmark(); up(on); sized(); look(); return true },
        // Somebody pressed Show: it runs and can be heard, whatever the site had set.
        start() { if (!video) return; video.muted = false; if (video.volume === 0) video.volume = 1; if (video.paused) video.play().catch(() => {}) },
        play() { if (video) video.play().catch(() => {}) },
        pause() { if (video) video.pause() },
        seek(t) { if (video) video.currentTime = t },
        volume(x) { if (video) { video.volume = x; video.muted = false } },
        quiet(on) { for (const e of document.querySelectorAll('video, audio')) e.muted = on },
        async hush(seconds) {
          const all = [...document.querySelectorAll('video, audio')].filter(e => !e.paused).map(e => [e, e.volume]), steps = Math.max(1, Math.round(seconds * 25));
          for (let i = 1; i <= steps; i++) { for (const [e, v] of all) e.volume = v * (1 - i / steps); await new Promise(r => setTimeout(r, seconds * 1000 / steps)) }
          for (const [e, v] of all) { e.pause(); e.volume = v }
        }
      };
      look();
    })();
    """#.replacingOccurrences(of: "__KEY__", with: UUID().uuidString)

    /// How the main video of one frame runs.
    struct Report: Equatable {
        var id = "", area = 0.0, position = 0.0, duration = 0.0, volume = 1.0, isPaused = true, hasEnded = false, isAd = false, isLocked = false
        /// Nil when the frame has no video, or went away.
        init?(_ body: Any) {
            guard let d = body as? [String: Any], d["has"] as? Bool == true, let id = d["id"] as? String else { return nil }
            func n(_ k: String) -> Double { (d[k] as? NSNumber)?.doubleValue ?? 0 }
            self.id = id; area = n("area"); position = n("t"); duration = n("d"); volume = n("volume")
            isPaused = d["paused"] as? Bool ?? true; hasEnded = d["ended"] as? Bool ?? false; isAd = d["ad"] as? Bool ?? false; isLocked = d["locked"] as? Bool ?? false
        }
    }
}

/// What the address field understands.
enum WebSearch: String, CaseIterable, Codable {
    case youtube, google
    var title: String { self == .youtube ? "YouTube" : "Google" }
    var home: URL { URL(string: self == .youtube ? "https://www.youtube.com/" : "https://www.google.com/")! }
    func results(_ words: String) -> URL {
        var c = URLComponents(string: self == .youtube ? "https://www.youtube.com/results" : "https://www.google.com/search")!
        c.queryItems = [URLQueryItem(name: self == .youtube ? "search_query" : "q", value: words)]
        // A plus sign would arrive as a space.
        c.percentEncodedQuery = c.percentEncodedQuery?.replacingOccurrences(of: "+", with: "%2B")
        return c.url!
    }
    /// An address opens, anything else is searched for. Nil for addresses a browser here must not open, such as files.
    func url(for text: String) -> URL? {
        let t = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !t.isEmpty else { return nil }
        guard !t.contains(where: \.isWhitespace) else { return results(t) }
        if t.range(of: "^https?://", options: [.regularExpression, .caseInsensitive]) != nil { return URL(string: t).flatMap { $0.host == nil ? nil : $0 } }
        if t.range(of: "^[A-Za-z][A-Za-z0-9+.-]*:(//|[^0-9/])", options: .regularExpression) != nil { return nil }
        let host = t.prefix { !"/?#:".contains($0) }.lowercased(), parts = host.split(separator: ".", omittingEmptySubsequences: false)
        let isLocal = host == "localhost" || (parts.count == 4 && parts.allSatisfy { UInt8($0) != nil })
        if isLocal { return URL(string: "http://" + t) }
        if parts.count > 1, parts.allSatisfy({ !$0.isEmpty }), let last = parts.last, last.count > 1, last.allSatisfy(\.isLetter) { return URL(string: "https://" + t) }
        return results(t)
    }
}
