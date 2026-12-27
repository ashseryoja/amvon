import SwiftUI
import Core
import Render

/// The button in the middle of the top bar. Pressed again, it goes back to the slides.
struct BrowserButton: View {
    @ObservedObject var ui: UIRegistry
    @ObservedObject var browser: Browser
    var body: some View {
        let open = ui.mode == "browser", live = browser.air == .on
        IconButton("globe", open ? "Back to the slides" : "Browser", active: open, size: 34) { ui.mode = open ? "show" : "browser" }
            .overlay(alignment: .topTrailing) { if live { Circle().fill(DS.live).frame(width: 9, height: 9).overlay { Circle().strokeBorder(.black, lineWidth: 1.5) } } }
            .accessibilityValue(live ? "On screen" : "")
    }
}

/// Takes the place of the slides: address, the page, and what of it people see.
struct BrowserView: View {
    let engine: MediaEngine
    @ObservedObject var browser: Browser
    init(_ e: MediaEngine) { engine = e; browser = e.browser }
    var body: some View {
        VStack(spacing: 0) {
            BrowserHeader(engine: engine, browser: browser)
            ZStack(alignment: .bottomLeading) {
                Hairline()
                if browser.isLoading { GeometryReader { g in Rectangle().fill(.white).frame(width: g.size.width * browser.progress, height: 1).animation(DS.Motion.quick, value: browser.progress) }.frame(height: 1) }
            }.frame(height: 1)
            content.frame(maxWidth: .infinity, maxHeight: .infinity)
            if browser.air != .off { Hairline(); AirStrip(browser: browser, live: engine.context.live) }
        }.overlay(alignment: .bottom) { NoticeBar(engine: engine).padding(.bottom, browser.air == .off ? 0 : 40) }
    }
    @ViewBuilder private var content: some View {
        if let p = browser.problem {
            EmptyState("wifi.exclamationmark", "The page did not open", hint: p) { Button("Try again") { browser.reload() }.buttonStyle(.ds(.primary)); Button("Start page") { browser.close() }.buttonStyle(.ds(.outline)) }
        } else if !browser.isOpen {
            EmptyState("globe", "Browser", hint: "Search or type an address above. People see and hear nothing of it until you press “Show on screen”.") {
                ForEach(WebSearch.allCases, id: \.self) { s in Button(s.title) { browser.open(s.home) }.buttonStyle(.ds(s == .youtube ? .primary : .outline)) }
            }
        } else if browser.isOnStage, let s = engine.session(Browser.id) {
            SurfaceView(feed: s.feed).accessibilityLabel("The video as people see it")
        } else { PagePanel(browser: browser) }
    }
}

private struct BrowserHeader: View {
    let engine: MediaEngine
    @ObservedObject var browser: Browser
    @State private var width = 0.0
    @State private var forgets = false
    var body: some View {
        let on = browser.air == .on || browser.air == .starting, roomy = width > 640
        HStack(spacing: 2) {
            IconButton("chevron.left", "Back") { browser.back() }.disabled(!browser.canGoBack || browser.isOnStage)
            IconButton("chevron.right", "Forward") { browser.forward() }.disabled(!browser.canGoForward || browser.isOnStage)
            IconButton(browser.isLoading ? "xmark" : "arrow.clockwise", browser.isLoading ? "Stop loading" : "Reload the page") { browser.isLoading ? browser.stopLoading() : browser.reload() }.disabled(!browser.isOpen || browser.isOnStage)
            AddressField(browser: browser, settings: engine.settings).padding(.horizontal, DS.Space.s).disabled(browser.isOnStage)
            if !on { IconButton(browser.listens ? "speaker.wave.2" : "speaker.slash", browser.listens ? "You hear the page. Click to silence it." : "The page is silent until it is on screen. Click to listen now.", active: browser.listens) { browser.listens.toggle() }.disabled(!browser.isOpen) }
            Menu {
                Button("Start page") { browser.close() }
                Button("Open in your own browser") { browser.openOutside() }.disabled(browser.address == nil)
                Button("Copy address") { browser.copyAddress() }.disabled(browser.address == nil)
                Section("Size of the page") { Button("Larger") { browser.zoom(1) }; Button("Smaller") { browser.zoom(-1) }; Button("Actual size") { browser.zoom(0) } }
                Divider()
                Button("Remove cookies and sign-ins…") { forgets = true }
            } label: { Image(systemName: "ellipsis").foregroundStyle(DS.ink2).frame(width: DS.Height.control, height: DS.Height.control).contentShape(.rect) }
                .menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize().help("More").accessibilityLabel("More")
            if browser.hasVideo, browser.problem == nil, roomy {
                Segments($browser.wantsPage, [.init(false, "Video"), .init(true, "Page")]).help("What people see: the video alone, filling the screen, or the whole page").padding(.trailing, DS.Space.s)
            }
            Button { browser.toggle() } label: {
                HStack(spacing: DS.Space.s) {
                    if on { Circle().fill(.white).frame(width: 7, height: 7) } else if !roomy { Image(systemName: "play.rectangle") }
                    if roomy || on { Text(on ? "On screen" : "Show on screen") }
                }
            }.buttonStyle(.ds(on ? .live : .primary)).disabled(!browser.isOpen || browser.problem != nil || browser.air == .leaving).fixedSize()
                .help(on ? "Take it off the screen" : browser.next == .video ? "Show the video alone, filling the screen" : "Show the page").accessibilityLabel(on ? "On screen. Take it off." : "Show on screen")
        }.padding(.horizontal, DS.Space.m).frame(height: 44)
            .onGeometryChange(for: Double.self) { $0.size.width } action: { width = $0 }
            .confirmationDialog("Remove cookies and sign-ins?", isPresented: $forgets) { Button("Remove", role: .destructive) { browser.forgetEverything() } } message: { Text("You will be signed out of every site in this browser. Your other browsers are not affected.") }
    }
}

private struct AddressField: View {
    @ObservedObject var browser: Browser
    @ObservedObject var settings: SettingsBox
    @State private var text = ""
    @FocusState private var focused: Bool
    var body: some View {
        HStack(spacing: DS.Space.s) {
            Menu {
                Section("Search with") { ForEach(WebSearch.allCases, id: \.self) { s in Toggle(s.title, isOn: Binding { settings.value.webSearch == s } set: { _ in settings.value.webSearch = s }) } }
            } label: { HStack(spacing: 4) { Text(settings.value.webSearch.title); Image(systemName: "chevron.down").font(.system(size: 8, weight: .semibold)) }.font(DS.caption).foregroundStyle(DS.ink3).contentShape(.rect) }
                .menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize().help("Where words are searched for").accessibilityLabel("Search with \(settings.value.webSearch.title)")
            TextField("Search or enter an address", text: $text).textFieldStyle(.plain).font(DS.small).focused($focused).accessibilityLabel("Address")
                .onSubmit { if browser.go(text) { focused = false; DispatchQueue.main.async { browser.web.window?.makeFirstResponder(browser.web) } } else { NSSound.beep() } }
                .onExitCommand { text = shown; focused = false }
        }.padding(.horizontal, DS.Space.l).frame(minWidth: 90, maxWidth: .infinity).frame(height: DS.Height.control).background(DS.raised, in: .capsule)
            .overlay { Capsule(style: .circular).strokeBorder(focused ? DS.line3 : DS.line).allowsHitTesting(false) }
            .onAppear { text = shown; if !browser.isOpen { DispatchQueue.main.async { focused = true } } }
            .onChange(of: browser.address) { if !focused || text.isEmpty { text = shown } }
            .onChange(of: browser.isOpen) { if browser.isOpen { focused = false } else { text = "" } }
            .onChange(of: focused) { text = focused ? browser.isOpen ? browser.address?.absoluteString ?? text : text : text.isEmpty || browser.isOpen ? shown : text; if focused { DispatchQueue.main.async { NSApp.sendAction(#selector(NSText.selectAll(_:)), to: nil, from: nil) } } }
            .onReceive(browser.focusAddress) { focused = true }
    }
    /// Without the parts nobody reads.
    private var shown: String {
        guard browser.isOpen, let u = browser.address, u.scheme != "about" else { return "" }
        let s = u.absoluteString.replacingOccurrences(of: "^https?://(www\\.)?", with: "", options: .regularExpression)
        return s.hasSuffix("/") ? String(s.dropLast()) : s
    }
}

/// Says what people see right now. It also keeps the rounded corners of the panel out of a page that is being shown.
private struct AirStrip: View {
    @ObservedObject var browser: Browser
    let live: LiveState
    @StateObject private var audience: Part<Bool>
    init(browser: Browser, live: LiveState) { self.browser = browser; self.live = live; _audience = StateObject(wrappedValue: Part(live) { $0.audienceEnabled }) }
    var body: some View {
        let video = browser.isOnStage, unseen = browser.air == .on && !audience.value
        HStack(spacing: DS.Space.m) {
            Circle().fill(unseen ? DS.warn : browser.air == .on ? DS.live : DS.ink4).frame(width: 7, height: 7)
            Text(browser.air == .starting ? "Getting ready…" : browser.air == .leaving ? "Leaving the screen…" : unseen ? "Audience is off. Only the preview shows it." : video ? "People see the video alone" : "People see the page as it is here").foregroundStyle(DS.ink2).lineLimit(1)
            if unseen { Button("Turn on Audience") { live.audienceEnabled = true }.buttonStyle(.plain).font(DS.small.weight(.medium)).foregroundStyle(DS.ink).underline().help("Turn the outputs for the audience on") }
            Spacer(minLength: DS.Space.m)
            if video, browser.air == .on {
                Image(systemName: "speaker.wave.1").foregroundStyle(DS.ink3).accessibilityHidden(true)
                SlimSlider("Volume of the video", value: Binding { browser.volume } set: { browser.setVolume($0) }).frame(width: 96).help("Volume of the video")
            }
        }.font(DS.small).padding(.horizontal, DS.Space.xl).frame(height: 36)
    }
}

/// Holds the page while the operator works with it.
struct PagePanel: NSViewRepresentable {
    let browser: Browser
    final class Host: NSView {
        weak var browser: Browser?
        override func viewDidMoveToWindow() { super.viewDidMoveToWindow(); if window != nil { browser?.attach(self) } }
        override func setFrameSize(_ s: NSSize) { let old = frame.size; super.setFrameSize(s); if s != old { browser?.resized() } }
    }
    func makeNSView(context: Context) -> Host { let v = Host(); v.browser = browser; return v }
    func updateNSView(_ v: Host, context: Context) {}
    static func dismantleNSView(_ v: Host, coordinator: ()) { v.browser?.detach(v) }
}
