import AVFoundation
import AppKit
import SwiftUI
import Testing
import Core
import ProFormat
import Render
@testable import Automation

private let folder = ProcessInfo.processInfo.environment["AMVON_DEMO"]

/// For looking at the interface by hand, skipped otherwise. `AMVON_DEMO=<new folder>` fills a workspace there, draws the settings pages into it
/// and serves the web remote on 127.0.0.1:8420 (code TEST-2345, view only VIEW-2345) for `AMVON_DEMO_SECONDS`.
@MainActor @Test(.enabled(if: folder != nil)) func demo() async throws {
    let root = URL(fileURLWithPath: folder!), c = AppContext(workspace: Workspace(root: root)), ws = c.workspace
    let d = try c.documents.create(named: "Morning welcome", in: ws.libraries[0])
    func slide(_ t: String, _ bg: ProColor) -> ProCue {
        var cue = ProCue.blank(size: ProSize(1920, 1080)); var s = cue.slide!; s.drawsBackground = true; s.background = bg
        s.elements = [ProElement(name: "Text", frame: ProRect(120, 240, 1680, 600), rtf: NSAttributedString(string: t, attributes: RichText.attributes(font: "Helvetica Neue Medium", size: 110, color: .white)).rtfData)]; cue.slide = s; return cue
    }
    d.edit("Fill") { p in
        let blue = ProColor(0.05, 0.13, 0.25), green = ProColor(0.04, 0.2, 0.17)
        let parts: [(String, ProColor, [String], ProColor)] = [("Intro", ProColor(0.62, 0.58, 0.24), ["Welcome\nWe begin at ten"], blue), ("Verse 1", ProColor(0.13, 0.55, 0.6), ["First line of the verse\nand the second one", "Third line follows here\nand the fourth closes it"], blue), ("Chorus", ProColor(0.82, 0.42, 0.2), ["Everybody sings\nthe short refrain", "Once more, a little louder"], green), ("Ending", ProColor(0.42, 0.45, 0.5), ["Thank you for coming"], blue)]
        p.cues = []; p.groups = []
        for (n, color, texts, bg) in parts { let cues = texts.map { slide($0, bg) }; var g = ProGroup(name: n, color: color); g.cueIDs = cues.map(\.id); p.cues += cues; p.groups.append(g) }
    }
    try d.save(); for n in ["Announcements", "Closing", "Interview questions"] { _ = try c.documents.create(named: n, in: ws.libraries[0]) }
    c.documents.current = d
    let timers = [TimerSpec(name: "Service starts", kind: .countdown(seconds: 300)), TimerSpec(name: "Talk", kind: .countdown(seconds: 1500))]; ws.timers.items = timers
    ws.props.items = [PropSpec(name: "Logo", slide: Data()), PropSpec(name: "Lower third", slide: Data())]; ws.looks.items.append(LookSpec(name: "Lyrics on the side"))
    ws.macros.items = [("Walk in", ProColor(0.13, 0.72, 0.65)), ("Lights down", ProColor(0.47, 0.36, 0.72)), ("Everything off", ProColor(0.8, 0.35, 0.3))].map { var m = MacroSpec(name: $0.0); m.color = $0.1; m.commands = [sign($0.0)]; return m }
    var list = Playlist(name: "Sunday morning"); list.items = [PlaylistItem(name: "Before the start", content: .header(.white)), PlaylistItem(name: "Morning welcome", content: .presentation(path: d.url.path, arrangement: nil)), PlaylistItem(name: "Missing song", content: .presentation(path: "/nowhere.pro", arrangement: nil))]; ws.playlists.items = [list]
    let tone = root.appendingPathComponent("Media/Rehearsal track.wav"), f = AVAudioFormat(standardFormatWithSampleRate: 22050, channels: 1)!, b = AVAudioPCMBuffer(pcmFormat: f, frameCapacity: 22050 * 95)!
    b.frameLength = b.frameCapacity; for i in 0..<Int(b.frameLength) { let t = Double(i) / 22050; b.floatChannelData![0][i] = Float(sin(t * 1400) * (0.35 + 0.3 * sin(t * 0.7)) * (0.6 + 0.4 * sin(t * 9))) }
    do { let w = try AVAudioFile(forWriting: tone, settings: f.settings); try w.write(from: b) }
    let song = MediaItem(name: "Rehearsal track", path: tone.path, kind: .audio)

    let m = AutomationModel(c), seq = d.content.sequence(), monday = Date()
    m.auth.set(StoredSecret("TEST-2345", isCode: true), for: .control); m.auth.set(StoredSecret("VIEW-2345", isCode: true), for: .view); _ = m.auth.issue(.control, name: "iPhone"); _ = m.auth.issue(.view, name: "Lobby tablet")
    m.player.open(d.url)
    m.player.edit("Fill") { t in t.audio = song; t.audioLength = 95; t.followsTimecode = true; t.timecodeStart = 3600
        t.cues = zip([0, 12, 25, 41, 56, 80.0], seq).map { TimelineCue(time: $0, command: .slide(presentation: d.url.path, cue: $1.cue.id), position: nil) } + [TimelineCue(time: 3, command: .macro(id: ws.macros.items[0].id, name: "Walk in")), TimelineCue(time: 41, command: .look(ws.looks.items[1].id)), TimelineCue(time: 84, command: .clearAll)] }
    m.scheduler.store.items = [ScheduledEvent(name: "Doors open", when: .weekly(days: [1], hour: 9, minute: 30, second: 0), command: .macro(id: ws.macros.items[0].id, name: "Walk in"), since: monday), ScheduledEvent(when: .weekly(days: [2, 3, 4, 5, 6], hour: 18, minute: 0, second: 30), command: .timer(timers[0].id, .start), since: monday), ScheduledEvent(name: "Rehearsal", when: .once(monday.addingTimeInterval(90000)), command: .slide(presentation: d.url.path, cue: seq[0].cue.id), since: monday)]
    var midi = MIDISettings(); midi.mappings = [MIDIMapping(channel: 1, kind: .note, number: 60, command: .nextSlide), MIDIMapping(device: "Pedal", channel: 1, kind: .control, number: 64, command: .clear(.slide)), MIDIMapping(channel: nil, kind: .program, number: 4, command: nil)]; m.settings.midi = midi
    m.settings.osc.allowed = ["127.0.0.1", "192.168.1.20"]; m.settings.network = NetworkSettings(isOn: true, port: 8420, interface: "lo0")
    #expect(await until { if case .running = m.serverState { return true }; return false })
    m.newCode(.view); m.auth.set(StoredSecret("VIEW-2345", isCode: true), for: .view)
    try await Task.sleep(for: .milliseconds(300))

    func draw<V: View>(_ name: String, _ size: CGSize, _ v: V) async throws {
        let w = NSWindow(contentRect: CGRect(origin: .zero, size: size), styleMask: [.titled], backing: .buffered, defer: false); w.isReleasedWhenClosed = false; w.appearance = NSAppearance(named: .darkAqua)
        let host = NSHostingView(rootView: v.frame(width: size.width, height: size.height, alignment: .top).background(DS.panel).font(DS.body).foregroundStyle(DS.ink).tint(.white).toggleStyle(.ds).preferredColorScheme(.dark)); host.sizingOptions = []; w.contentView = host; w.setContentSize(size); w.layoutIfNeeded(); try await Task.sleep(for: .milliseconds(400)); w.displayIfNeeded()
        let view = w.contentView!, rep = try #require(view.bitmapImageRepForCachingDisplay(in: view.bounds)); view.cacheDisplay(in: view.bounds, to: rep); try rep.representation(using: .png, properties: [:])?.write(to: root.appendingPathComponent(name + ".png")); w.close()
    }
    try await draw("network", CGSize(width: 640, height: 900), NetworkSettingsPage(model: m).padding(20)); try await draw("midi", CGSize(width: 640, height: 480), MIDISettingsPage(model: m, midi: m.midi).padding(20)); try await draw("osc", CGSize(width: 640, height: 720), OSCSettingsPage(model: m, osc: m.osc).padding(20))
    try await draw("picker", CGSize(width: 580, height: 400), CommandPicker(context: c) { _ in })
    [ws.playlists.save, ws.timers.save, ws.props.save, ws.macros.save, ws.looks.save, m.scheduler.store.save, m.player.library.store.save].forEach { $0() }

    // Stand-ins for the modules that own timers and sound.
    let deck = Deck(); deck.status = PlaybackStatus(position: 12, duration: 95, isPlaying: true); c.playback = deck; c.live.audio = LiveMedia(song); c.live.audienceEnabled = true
    c.commands.register { if case .timer(let id, let t) = $0 { c.live.timerText[id] = t == .start ? "4:59" : t == .reset ? "5:00" : c.live.timerText[id]; return true }; return false }
    let end = Date().addingTimeInterval(Double(ProcessInfo.processInfo.environment["AMVON_DEMO_SECONDS"] ?? "0") ?? 0); var left = 300
    while Date() < end { left -= 1; c.live.timerText[timers[0].id] = String(format: "%d:%02d", left / 60, left % 60); deck.status?.position += 1; for a in deck.done { if case .toggle = a { deck.status?.isPlaying.toggle() }; if case .seek(let s) = a { deck.status?.position = s } }; deck.done = []; try await Task.sleep(for: .seconds(1)) }
    m.server.stop()
}

/// A command that leaves a trace and needs nothing set up: it shows the prop called this.
func sign(_ name: String) -> Command { .prop(signID(name), on: true) }
func signID(_ name: String) -> UUID { var b = Array(name.utf8.prefix(16)); b += Array(repeating: 0, count: 16 - b.count); return UUID(uuid: (b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15])) }
