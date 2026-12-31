import Core
import ProFormat
import Render
import SwiftUI

struct GeneralSettings: View {
    @ObservedObject var model: ShowModel
    @AppStorage(UIRegistry.menuBarKey) private var isInMenuBar = true
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.m) {
            SectionLabel("Presentations")
            Field("Size of new slides") { SizePicker(size: model.binding(\.slideSize)) }
            Field("Transition between slides") { TransitionFields($model.options.transition, label: "Transition between slides", look: .pill) }
            SectionLabel("Showing").padding(.top, DS.Space.l)
            Field("A slide goes on air with") { Segments(model.binding(\.clickShows), [.init(true, "One click"), .init(false, "Double-click")]) }
            Toggle("After the last slide, go on with the playlist", isOn: model.binding(\.continuesPlaylist))
            Toggle("Edits change the slide on air at once", isOn: model.binding(\.updatesLive))
            Toggle("Show the screen and the music in the menu bar", isOn: $isInMenuBar)
            SectionLabel("Thumbnails").padding(.top, DS.Space.l)
            Toggle("Draw slides in the theme of the current look", isOn: model.binding(\.usesTheme))
            Toggle("Show background pictures and videos", isOn: model.binding(\.showsMedia))
            Field("Size") { SlimSlider("Thumbnail size", value: model.binding(\.size), in: 120...520).frame(width: 180) }
        }
    }
}
/// Names, colours and keys offered for groups; the same without keys for slide labels.
struct NamedColorSettings: View {
    @ObservedObject var store: Store<NamedColor>
    let hint: String, hasKeys: Bool, noun: String
    @State private var dragging: Int?
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.m) {
            Text(hint).font(DS.small).foregroundStyle(DS.ink3)
            VStack(spacing: DS.Space.s) { ForEach(store.items.indices, id: \.self) { i in row(i) } }
            Button("Add \(noun)") { store.items.append(NamedColor("New \(noun)", ProColor(0.42, 0.45, 0.50))) }.buttonStyle(.ds(.outline))
        }
    }
    @ViewBuilder private func row(_ i: Int) -> some View {
        let item = store.items[i], clash = item.key.map { k in store.items.enumerated().contains { $0.offset != i && $0.element.key == k } } ?? false
        HStack(spacing: DS.Space.m) {
            ColorPicker("Colour of \(item.name)", selection: Binding { store.items.indices.contains(i) ? store.items[i].color.ui : .clear } set: { if store.items.indices.contains(i) { store.items[i].color = ProColor(NSColor($0)) } }, supportsOpacity: false).labelsHidden()
            TextField("Name", text: Binding { store.items.indices.contains(i) ? store.items[i].name : "" } set: { if store.items.indices.contains(i) { store.items[i].name = $0 } }).dsField()
            if hasKeys {
                Choice("Key of \(item.name)", current: item.key ?? "No key", look: .pill) { Button("No key") { store.items[i].key = nil }; ForEach(1...26, id: \.self) { k in Button(ProKey.name(k)!) { store.items[i].key = ProKey.name(k) } } }.frame(width: 84, alignment: .leading)
                Image(systemName: "exclamationmark.triangle").foregroundStyle(DS.warn).opacity(clash ? 1 : 0).help("Another group uses this key too").accessibilityHidden(!clash)
            }
            IconButton("chevron.up", "Move up") { store.items.swapAt(i, i - 1) }.disabled(i == 0)
            IconButton("chevron.down", "Move down") { store.items.swapAt(i, i + 1) }.disabled(i == store.items.count - 1)
            IconButton("trash", "Remove \(item.name)") { store.items.remove(at: i) }
        }
    }
}
