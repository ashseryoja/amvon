import Core
import Render
import SwiftUI

/// Everything that plays, one row for each layer, and below them what `footer` makes of whether there was anything.
struct LaneList<Footer: View>: View {
    let engine: MediaEngine, inspects: Bool, footer: (_ isEmpty: Bool) -> Footer
    @ObservedObject private var video: TransportLane
    @ObservedObject private var audio: TransportLane
    @ObservedObject private var announcements: TransportLane
    @ObservedObject private var web: TransportLane
    init(_ e: MediaEngine, inspects: Bool = true, @ViewBuilder footer: @escaping (_ isEmpty: Bool) -> Footer) { engine = e; self.inspects = inspects; self.footer = footer; video = e.video; audio = e.audio; announcements = e.announcements; web = e.web }
    var body: some View {
        // Still pictures of announcements have nothing to steer; their slides show which one is up.
        let lanes = [(web, web.item != nil), (video, video.item != nil), (announcements, announcements.item?.kind == .video), (audio, audio.item != nil)].filter(\.1).map(\.0)
        VStack(spacing: 0) {
            ForEach(lanes, id: \.layer) { l in if l !== lanes.first { Hairline() }; LaneView(engine: engine, lane: l, inspects: inspects) }
            footer(lanes.isEmpty)
        }
    }
}

/// What hangs from the icon in the menu bar: what plays, how loud, and a playlist to start.
struct NowPlaying: View {
    let engine: MediaEngine
    init(_ e: MediaEngine) { engine = e }
    var body: some View {
        LaneList(engine, inspects: false) { isEmpty in
            if isEmpty { HStack(spacing: DS.Space.m) { Image(systemName: "play.circle").font(DS.body); Text("Nothing is playing").font(DS.small); Spacer(minLength: 0) }.foregroundStyle(DS.ink3).padding(.horizontal, DS.Space.l).frame(height: 44) }
            Hairline()
            HStack(spacing: DS.Space.s) { MasterVolume(settings: engine.settings); PlaylistStart(engine: engine) }.padding(.leading, DS.Space.l).padding(.trailing, DS.Space.m).frame(height: 44)
        }
    }
}
/// Starts one of the playlists: those of the DJ panel do what their button there does.
private struct PlaylistStart: View {
    let engine: MediaEngine
    @ObservedObject private var store: Store<MediaPlaylist>
    @ObservedObject private var dj: DJ
    init(engine e: MediaEngine) { engine = e; store = e.context.workspace.media; dj = e.dj }
    var body: some View {
        let pads = engine.library.djPlaylists, others = engine.library.playlists(audio: true).filter { !$0.items.isEmpty }
        if !(pads + others).isEmpty {
            IconMenu("music.note.list", "Start a playlist", size: 28) {
                ForEach(pads) { p in Tick(p.name, dj.current == p.id) { engine.context.commands.run(.playlist(p.id, .press)) } }
                if !pads.isEmpty, !others.isEmpty { Divider() }
                ForEach(others) { p in Button(p.name) { if let t = engine.library.pick(from: p, after: nil, wraps: true) { engine.play(t) } } }
            }
        }
    }
}
