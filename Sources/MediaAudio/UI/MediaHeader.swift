import SwiftUI
import Core
import Render

/// What the header of the media has room for. The panel can be made so narrow that not everything fits; what is needed least gives way first and moves behind the dots.
struct HeaderRoom: Equatable {
    /// Thumbnail size, length of the transition, kind of transition, and the search with the way of showing.
    let slider, length, transition, search: Bool
    init(_ width: Double, missing: Bool = false) {
        let w = width - (missing ? 90 : 0)
        slider = w >= 600; length = w >= 520; transition = w >= 450; search = w >= 380
    }
}

/// The bar above the media: what is open, the search, the transition and how the items are shown.
struct MediaHeader<Places: View>: View {
    let engine: MediaEngine, title: String, count: Int, missing: Int, showsInputs: Bool, isFolded: Bool, canUnfold: Bool, transition: Core.Transition, create: (String) -> Void, add: () -> Void, find: () -> Void, places: Places
    @ObservedObject var model: BinModel
    @ObservedObject var settings: SettingsBox
    @Binding var naming: Naming?
    @State private var width = 1000.0
    @State private var searches = false
    @Environment(\.accessibilityReduceMotion) private var still
    init(_ e: MediaEngine, _ m: BinModel, title: String, count: Int, missing: Int, showsInputs: Bool, isFolded: Bool, canUnfold: Bool, transition: Core.Transition, naming: Binding<Naming?>, create: @escaping (String) -> Void, add: @escaping () -> Void, find: @escaping () -> Void, @ViewBuilder places: () -> Places) {
        engine = e; model = m; settings = e.settings; self.title = title; self.count = count; self.missing = missing; self.showsInputs = showsInputs; self.isFolded = isFolded; self.canUnfold = canUnfold; self.transition = transition; _naming = naming; self.create = create; self.add = add; self.find = find; self.places = places()
    }
    var body: some View {
        let room = HeaderRoom(width, missing: missing > 0), finds = !room.search && (searches || !model.search.isEmpty)
        HStack(spacing: DS.Space.m) {
            if canUnfold { IconButton("sidebar.left", isFolded ? "Show the list of playlists" : "Hide the list of playlists", size: 28) { settings.value.hidesLists.toggle() }.padding(.leading, -DS.Space.s) }
            if finds { SearchField("Search media", text: $model.search, look: .pill, typesAtOnce: true, move: { _ in find() }, submit: find) { searches = false } } else {
                heading(room)
                Spacer(minLength: 0)
                if room.search { SearchField("Search media", text: $model.search, look: .pill, move: { _ in find() }, submit: find).frame(minWidth: 90, idealWidth: 160, maxWidth: 170) }
                else { IconButton("magnifyingglass", "Search media", size: 28) { searches = true } }
            }
            if room.length { TransitionFields(transition, label: "Transition between media", look: .smallPill, set: set) }
            else if room.transition { Choice("Transition between media", current: transition.kind.title, look: .smallPill) { kinds } }
            if room.slider, !settings.value.showsList { SlimSlider("Thumbnail size", value: $settings.value.thumbnailWidth, in: 84...260).frame(width: 64).help("Thumbnail size") }
            if room.search { IconButton(settings.value.showsList ? "square.grid.2x2" : "list.bullet", showing, size: 28) { settings.value.showsList.toggle() } }
            if !room.transition {
                IconMenu("ellipsis", "More for the media", size: 28) {
                    Menu("Transition between media") { kinds }
                    if !room.search { Button(showing) { settings.value.showsList.toggle() } }
                }
            }
            if showsInputs { InputMenu(engine: engine, devices: engine.devices) } else { IconButton("plus", "Add files", size: 28, action: add) }
        }.padding(.leading, DS.Space.l).padding(.trailing, DS.Space.m).frame(height: 44).frame(maxWidth: .infinity)
            .onGeometryChange(for: Double.self) { $0.size.width } action: { width = $0 }
    }
    private var showing: String { settings.value.showsList ? "Show as grid" : "Show as list" }
    @ViewBuilder private func heading(_ room: HeaderRoom) -> some View {
        if isFolded {
            // With the list away, its choices are behind the title.
            Menu { places } label: { HStack(spacing: DS.Space.s) { Text(title).font(DS.strong).lineLimit(1); Image(systemName: "chevron.down").font(DS.text(8, .medium)).foregroundStyle(DS.ink3) }.contentShape(.rect) }
                .menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).layoutPriority(1).help("Choose a playlist").namePopover($naming, .new, "New playlist", action: "Create", done: create)
        } else { Text(title).font(DS.strong).lineLimit(1).truncationMode(.tail).layoutPriority(1) }
        if room.search { Text("\(count)").font(DS.small.monospacedDigit()).foregroundStyle(DS.ink3).fixedSize() }
        if missing > 0 {
            Button { engine.locateAll() } label: { Label(room.search ? "\(missing) missing" : "\(missing)", systemImage: "questionmark.folder").font(DS.small).foregroundStyle(DS.bad).lineLimit(1).fixedSize().frame(minHeight: 28).contentShape(.rect) }
                .buttonStyle(.plain).help("\(missing) \(missing == 1 ? "file was" : "files were") not found. Search a folder for them").accessibilityLabel("Find \(missing) missing files")
        }
    }
    private func set(_ t: Core.Transition?) { if let t { engine.context.live.mediaTransition = t } }
    private var kinds: some View { ForEach(Core.Transition.Kind.allCases, id: \.self) { k in Tick(k.title, k == transition.kind) { set(Core.Transition(k, duration: transition.duration > 0 ? transition.duration : 0.5)) } } }
}

/// Which name is being asked for in the list of playlists.
enum Naming: Equatable { case new, playlist(UUID), folder(of: UUID), renamedFolder(String) }
extension View {
    /// The question for a name hangs from what is named.
    func namePopover(_ naming: Binding<Naming?>, _ mine: Naming, _ title: String, name: String = "", action: String = "Save", done: @escaping (String) -> Void) -> some View {
        popover(isPresented: Binding { naming.wrappedValue == mine } set: { if !$0, naming.wrappedValue == mine { naming.wrappedValue = nil } }, arrowEdge: .bottom) { NamePrompt(title, name: name, action: action, done: done) }
    }
}
