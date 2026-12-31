import SwiftUI
import Core
import Render

/// Chooses a presentation from all libraries. Type to search, arrows to move, Return to choose.
struct PresentationPicker: View {
    let context: AppContext, player: TimelinePlayer, choose: (URL) -> Void
    @State private var search = ""
    @State private var cursor = ListCursor<URL>()
    var body: some View {
        let used = Set(player.library.store.items.map(\.path)), wanted = SearchText(search)
        let all = context.workspace.libraries.flatMap { l in context.workspace.presentations(in: l).map { (url: $0, library: l.name, name: $0.deletingPathExtension().lastPathComponent) } }.filter { wanted.matches($0.name) }, urls = all.map(\.url)
        VStack(spacing: 0) {
            SearchField("Search presentations", text: $search, typesAtOnce: true, move: { cursor.move($0, in: urls) }, submit: { if let u = cursor.row(in: urls) { choose(u) } }).padding(DS.Space.m)
            ScrollViewReader { scroll in
                ScrollView { LazyVStack(spacing: 2) { ForEach(all, id: \.url) { p in
                    Button { choose(p.url) } label: { HStack(spacing: DS.Space.m) {
                        Text(p.name).lineLimit(1).help(p.name); Spacer(minLength: 0)
                        if used.contains(player.library.key(p.url)) { Image(systemName: "timeline.selection").font(DS.small).foregroundStyle(DS.ink2).help("Has a timeline").accessibilityLabel("Has a timeline") }
                        Text(p.library).font(DS.small).foregroundStyle(DS.ink3).lineLimit(1)
                    }.dsRow(selected: cursor.row(in: urls) == p.url) }.buttonStyle(.plain).id(p.url)
                } }.padding([.horizontal, .bottom], DS.Space.m) }.onChange(of: cursor) { if let u = cursor.row(in: urls) { scroll.scrollTo(u) } }
            }.overlay { if all.isEmpty { EmptyState("magnifyingglass", "Nothing found", hint: "Try another word.") } }
        }.frame(width: 360, height: 380).dsText().onChange(of: search) { cursor.reset() }
    }
}
