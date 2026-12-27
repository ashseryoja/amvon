import Core
import SwiftUI

/// Size on the screen and what happens at the end, lying open in a context menu: they are what is changed most, often a moment before the media is needed.
/// The same for items of the bins, for playlists and for media on a slide.
public struct MediaChoiceMenu: View {
    let item: MediaItem, inList: Bool, change: (@escaping (inout MediaItem) -> Void) -> Void
    public init(_ item: MediaItem, inList: Bool = true, change: @escaping (@escaping (inout MediaItem) -> Void) -> Void) { self.item = item; self.inList = inList; self.change = change }
    public var body: some View {
        let ends = MediaEnd.choices(item.kind, inList: inList), times = item.kind != .image && item.playback == .loop ? item.settings.loopCount : nil
        if item.kind != .audio {
            Section("Size on screen") { ForEach(MediaScaling.choices, id: \.self) { s in Toggle(s.title, isOn: Binding { item.scaling == s } set: { _ in change { $0.scaling = s } }) } }
        }
        if !ends.isEmpty {
            Section(item.kind == .image ? "Time on screen" : "Playback") {
                ForEach(ends, id: \.self) { e in Toggle(e.title(item), isOn: Binding { times == nil && MediaEnd(item) == e } set: { _ in change { i in if MediaEnd.choices(i.kind, inList: inList).contains(e) { e.apply(to: &i) } } }) }
                if let times { Toggle("Loop \(times) times", isOn: .constant(true)) }
            }
        }
    }
}
