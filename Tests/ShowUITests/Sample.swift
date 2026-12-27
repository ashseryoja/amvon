import AppKit
import Foundation
import ProFormat
import Testing
@testable import Core
@testable import Render
@testable import ShowUI

@MainActor func temporaryContext() -> AppContext { AppContext(workspace: Workspace(root: FileManager.default.temporaryDirectory.appendingPathComponent("amvon-show-\(UUID())"))) }
func rtf(_ s: String, size: Double = 90, color: ProColor = .white) -> Data { NSAttributedString(string: s, attributes: RichText.attributes(font: "Helvetica Neue Medium", size: size, color: color)).rtfData! }
func slide(_ text: String, second: String? = nil, size: Double = 90) -> ProCue {
    var c = ProCue.blank(size: ProSize(1920, 1080)), s = c.slide!
    s.elements = [ProElement(name: "Original", frame: ProRect(120, second == nil ? 290 : 160, 1680, 500), rtf: rtf(text, size: size))]
    if let second { s.elements.append(ProElement(name: "Translation", frame: ProRect(120, 700, 1680, 220), rtf: rtf(second, size: 54, color: ProColor(0.8, 0.85, 0.9)))) }
    c.slide = s
    return c
}
/// A presentation from group names and the words of their slides.
func song(_ name: String, _ groups: [(String, [String])], colors: [NamedColor] = []) -> ProPresentation {
    var p = ProPresentation(name: name); p.groups = []; p.cues = []
    for (g, words) in groups {
        let cues = words.map { slide($0) }, look = colors.first { $0.name == g }
        var group = ProGroup(name: g, color: look?.color ?? ProColor(0.4, 0.4, 0.45))
        if let k = look?.key.flatMap(ProKey.code) { group.hotKey = k }
        group.cueIDs = cues.map(\.id); p.groups.append(group); p.cues += cues
    }
    return p
}
extension ProPresentation {
    /// Words in running order, for comparing.
    func words(_ arrangement: String? = nil) -> [String] { sequence(arrangement: arrangement).map { $0.cue.slide!.elements.map(RichText.plain).joined(separator: "/") } }
    func id(_ word: String) -> String { cues.first { $0.slide?.elements.first.map(RichText.plain) == word }!.id }
    var outline: String { groups.map { g in g.name + ":" + g.cueIDs.map { RichText.plain(cue($0)!.slide!.elements[0]) }.joined(separator: ",") }.joined(separator: " ") }
    func reread() throws -> ProPresentation { try ProPresentation(data: encoded()) }
}
extension SlideEntry { var words: String { info.slide!.elements.first.map(RichText.plain) ?? "" } }
@MainActor func open(_ p: ProPresentation, in c: AppContext, library: Int = 0) throws -> PresentationDocument {
    let url = c.workspace.libraries[library].url.appendingPathComponent(p.name + ".pro")
    try p.encoded().write(to: url)
    let d = try c.documents.document(url)
    c.documents.current = d
    return d
}
/// Lets changes that arrive on the next turn of the run loop arrive.
@MainActor func settle(_ seconds: Double = 0.02) async { try? await Task.sleep(for: .seconds(seconds)) }
@MainActor func wait(_ seconds: Double = 5, until done: @MainActor () -> Bool) async -> Bool {
    let end = Date().addingTimeInterval(seconds)
    while !done() { if Date() > end { return false }; try? await Task.sleep(for: .milliseconds(20)) }
    return true
}

/// Fills a workspace with neutral content of our own for looking at the interface.
@MainActor enum Sample {
    static func fill(_ ws: Workspace, many: Int = 0) throws {
        let colors = ws.groupColors.items, main = ws.libraries[0]
        let evening = try LibraryFiles(context: AppContext(workspace: ws)).createLibrary("Evening")
        func save(_ p: ProPresentation, _ l: Library) throws { try p.encoded().write(to: l.url.appendingPathComponent(p.name + ".pro")) }
        ws.slideLabels.items = [NamedColor("Quiet", ProColor(0.35, 0.55, 0.85)), NamedColor("Full band", ProColor(0.85, 0.45, 0.25)), NamedColor("Repeat", ProColor(0.45, 0.7, 0.4))]
        var macro = MacroSpec(name: "Warm lights"); macro.commands = [sign("Lights")]; ws.macros.items = [macro, MacroSpec(name: "Walk-in")]
        let timer = TimerSpec(name: "Start", kind: .countdown(seconds: 300)); ws.timers.items = [timer]
        ws.props.items = [PropSpec(name: "Corner sign", slide: ProSlide(size: ProSize(1920, 1080)).raw.encoded())]
        ws.stageLayouts.items = [StageLayoutSpec(name: "Words"), StageLayoutSpec(name: "Clock")]

        var p = song("Morning river", [
            ("Verse 1", ["Morning opens over the river\nlight is walking on the stones", "Every window learns a colour\nevery street a softer tone"]),
            ("Chorus", ["Rise and carry the day\nhand in hand along the way", "Rise and carry the day"]),
            ("Verse 2", ["Evening gathers in the garden\nlamps are talking to the trees", "All the hurry of the city\nfolds itself into the breeze"]),
            ("Bridge", ["And we go on, and we go on"]), ("Ending", ["Along the way"]), ("Blank", [""]),
        ], colors: colors)
        let picture = try gradient(ws.mediaURL.appendingPathComponent("dawn.png"))
        let c = AppContext(workspace: ws)
        p.change([p.cues[0].id]) { $0.add(ProAction(media: MediaFiles.item(picture)!, size: ProSize(1600, 900))); $0.label = ProLabel("Quiet", color: ws.slideLabels.items[0].color) }
        p.change([p.cues[2].id]) { $0.add(ProAction(.macro(id: macro.id, name: macro.name), in: c)!); $0.add(ProAction(.timer(timer.id, .start), in: c)!); $0.add(ProAction(.clear(.props), in: c)!) }
        p.change([p.cues[3].id]) { $0.advance = ProAdvance(.next, after: 8); $0.hotKey = ProKey.code("Q") }
        p.change([p.cues[5].id]) { $0.isEnabled = false }
        p.change([p.cues[6].id]) { var s = $0.slide!; s.elements[0].frame.height = 60; $0.slide = s; $0.label = ProLabel("Full band", color: ws.slideLabels.items[1].color) }
        p.change([p.cues[7].id]) { var a = ProAction(media: MediaItem(name: "gone", path: "/nowhere/gone.mov", kind: .video)); a.isEnabled = true; $0.add(a) }
        let g = p.groups.map(\.id)
        p.addArrangement("Short", groupIDs: [g[0], g[1], g[4]]); p.addArrangement("Sunday", groupIDs: [g[0], g[1], g[2], g[1], g[3], g[1], g[1], g[4]])
        try save(p, main)
        try save(song("Harbour lights", [("Verse 1", ["Ships are sleeping in the harbour", "Ropes are humming in the wind"]), ("Chorus", ["Keep the light on, keep the light on"])], colors: colors), main)
        try save(song("Paper kites", [("Intro", ["Paper kites above the rooftops"]), ("Verse 1", ["Strings of thread and little knots", "Up and up beyond the wires"])], colors: colors), main)
        try save(song("Утренний свет", [("Verse 1", ["Тихий свет ложится на дорогу", "Город просыпается не спеша"]), ("Chorus", ["Пойте громче, пойте вместе"])], colors: colors), evening)
        try save(song("Welcome", [("Intro", ["Welcome", "Doors open at ten"])], colors: colors), evening)
        for n in 0..<many { try save(song("Exercise \(n + 1)", [("Verse 1", ["One \(n)", "Two \(n)"]), ("Chorus", ["Three \(n)"])], colors: colors), main) }
        func entry(_ l: Library, _ n: String, _ arrangement: String? = nil) -> PlaylistItem { PlaylistItem(name: n, content: .presentation(path: l.url.appendingPathComponent(n + ".pro").standardizedFileURL.path, arrangement: arrangement)) }
        var plan = Playlist(name: "27 December")
        plan.items = [PlaylistItem(name: "Before the start", content: .header(ProColor(0.13, 0.55, 0.60))), entry(evening, "Welcome"), PlaylistItem(name: "dawn", content: .media(path: picture.path)),
                      PlaylistItem(name: "Music", content: .header(ProColor(0.82, 0.42, 0.20))), entry(main, "Morning river", p.arrangements[1].id), entry(main, "Harbour lights"), PlaylistItem(name: "Closing song", content: .placeholder), entry(main, "Lost song")]
        var archive = Playlist(name: "20 December"); archive.folder = "December"; var more = Playlist(name: "13 December"); more.folder = "December"
        ws.playlists.items = [plan, archive, more]
        ws.playlists.save(); ws.macros.save(); ws.timers.save(); ws.props.save(); ws.stageLayouts.save(); ws.slideLabels.save(); ws.reloadLibraries()
    }
    /// A quiet gradient, drawn here so that no outside picture is needed.
    static func gradient(_ url: URL, _ a: ProColor = ProColor(0.10, 0.20, 0.34), _ b: ProColor = ProColor(0.86, 0.52, 0.34)) throws -> URL {
        let ctx = CGContext(data: nil, width: 1600, height: 900, bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
        ctx.drawLinearGradient(CGGradient(colorsSpace: nil, colors: [a.cg, b.cg] as CFArray, locations: [0, 1])!, start: .zero, end: CGPoint(x: 1600, y: 900), options: [])
        try NSBitmapImageRep(cgImage: ctx.makeImage()!).representation(using: .png, properties: [:])!.write(to: url)
        return url
    }
}

/// A command that leaves a trace and needs nothing set up: it shows the prop called this.
func sign(_ name: String) -> Command { .prop(signID(name), on: true) }
func signID(_ name: String) -> UUID { var b = Array(name.utf8.prefix(16)); b += Array(repeating: 0, count: 16 - b.count); return UUID(uuid: (b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15])) }
