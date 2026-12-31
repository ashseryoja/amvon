import SwiftUI
import Core
import ProFormat
import Render

/// Writes presentations, or a whole playlist, in formats of other programs.
struct ExportPage: View {
    @ObservedObject var model: InterchangeModel
    @State private var all: [(library: String, songs: [URL])] = []
    private var options: Binding<ExportOptions> { model.bind(\.export) }
    private var shown: [(library: String, songs: [URL])] {
        let q = SearchText(model.exports.search)
        return q.isEmpty ? all : all.map { ($0.library, $0.songs.filter { q.matches($0.deletingPathExtension().lastPathComponent) }) }.filter { !$0.1.isEmpty }
    }
    private var isReady: Bool { model.exports.usesPlaylist ? model.ws.playlists.items.contains { $0.id == model.exports.playlist && !ExportRun.songs(of: $0).isEmpty } : !model.exports.chosen.isEmpty }
    var body: some View {
        Working(job: model.job(.export), model: model) {
            VStack(spacing: 0) {
                PanelHeader("Export", detail: model.exports.usesPlaylist || model.exports.chosen.isEmpty ? nil : "\(model.exports.chosen.count) chosen") { Segments($model.exports.usesPlaylist, [.init(false, "Presentations"), .init(true, "Playlist")]) }
                HStack(spacing: 0) {
                    if model.exports.usesPlaylist { playlists } else { songs }
                    Hairline(vertical: true)
                    choices.frame(width: 320)
                }
                Footer { Text(options.wrappedValue.format.help).font(DS.small).foregroundStyle(DS.ink3).lineLimit(2); Spacer(); Button("Export…") { model.startExport() }.buttonStyle(.ds(.primary)).keyboardShortcut(.defaultAction).disabled(!isReady) }
            }
        }.onReceive(model.ws.$libraries, perform: list).onAppear {
            if model.exports.chosen.isEmpty, let u = model.context.documents.current?.url.standardizedFileURL, all.contains(where: { $0.songs.contains { $0.standardizedFileURL == u } }) { model.exports.chosen = [u] }
            if model.exports.playlist == nil { model.exports.playlist = model.ws.playlists.items.first?.id }
        }
    }
    /// The libraries were read again: new songs come in, and those that are gone cannot be chosen any more.
    private func list(_ libraries: [Library]) {
        all = libraries.map { ($0.name, model.ws.presentations(in: $0)) }.filter { !$0.1.isEmpty }
        let left = model.exports.chosen.intersection(all.flatMap(\.songs).map(\.standardizedFileURL)); if left != model.exports.chosen { model.exports.chosen = left }
    }
    private var songs: some View {
        VStack(spacing: 0) {
            SearchField(text: $model.exports.search).padding(DS.Space.m)
            if shown.isEmpty { EmptyState("books.vertical", all.isEmpty ? "No presentations yet" : "Nothing found", hint: all.isEmpty ? "Import or create one first." : "Try another word.") } else {
                ScrollView {
                    LazyVStack(alignment: .leading, spacing: 2) {
                        ForEach(shown, id: \.library) { l in
                            let keys = Set(l.songs.map(\.standardizedFileURL)), full = keys.isSubset(of: model.exports.chosen)
                            HStack { SectionLabel(l.library); Button(full ? "None" : "All") { if full { model.exports.chosen.subtract(keys) } else { model.exports.chosen.formUnion(keys) } }.buttonStyle(.ds()) }.padding(.leading, DS.Space.m)
                            ForEach(l.songs, id: \.self) { u in
                                let k = u.standardizedFileURL
                                CheckRow(u.deletingPathExtension().lastPathComponent, isOn: Binding { model.exports.chosen.contains(k) } set: { if $0 { model.exports.chosen.insert(k) } else { model.exports.chosen.remove(k) } })
                            }
                        }
                    }.padding(.horizontal, DS.Space.m).padding(.bottom, DS.Space.m)
                }
            }
        }
    }
    @ViewBuilder private var playlists: some View {
        let list = model.ws.playlists.items
        if list.isEmpty { EmptyState("list.bullet", "No playlists yet", hint: "Make one in the show view.") } else {
            ScrollView { LazyVStack(spacing: 2) { ForEach(list) { p in
                Button { model.exports.playlist = p.id } label: { HStack { Text(p.name).lineLimit(1); Spacer(); Text(plural(p.items.count, "item")).font(DS.small).foregroundStyle(DS.ink3) }.dsRow(selected: model.exports.playlist == p.id) }.buttonStyle(.plain)
            } }.padding(DS.Space.m) }
        }
    }
    private var choices: some View {
        let o = options, f = o.wrappedValue.format
        return ScrollView {
            VStack(alignment: .leading, spacing: DS.Space.xl) {
                VStack(spacing: 2) {
                    SectionLabel("Format").padding(.bottom, DS.Space.xs)
                    ForEach(ExportOptions.Format.allCases, id: \.self) { x in
                        Button { o.wrappedValue.format = x } label: { HStack(spacing: DS.Space.m) { Image(systemName: x.symbol).font(DS.small).foregroundStyle(DS.ink3).frame(width: 18); Text(x.title); Spacer(); if f == x { Image(systemName: "checkmark").font(DS.small) } }.dsRow(selected: f == x) }.buttonStyle(.plain).accessibilityAddTraits(f == x ? .isSelected : [])
                    }
                }
                if f == .pdf || f == .png || f == .text {
                    VStack(spacing: DS.Space.s) {
                        SectionLabel("Options")
                        if f == .pdf { Field("Slides per page") { Choice("Slides per page", o.perPage, [1, 3, 6, 9, 12].map { ($0, "\($0)") }, look: .pill) } }
                        if f == .png || f == .pdf && o.wrappedValue.perPage == 1 { Field("Width") { Segments(o.width, [.init(1280, "1280"), .init(1920, "1920"), .init(3840, "3840")]) } }
                        if f == .text || f == .pdf && o.wrappedValue.perPage > 1 { Toggle("Group names", isOn: o.groupNames).toggleStyle(.ds) }
                        if f != .text {
                            Toggle("Style of the main screen", isOn: o.usesLook).toggleStyle(.ds).help("As the main screen shows them in the current look, instead of their own style")
                            Toggle("Background pictures", isOn: o.includesMedia).toggleStyle(.ds)
                        }
                        if f == .png { Toggle("Transparent background", isOn: o.transparent).toggleStyle(.ds) }
                        Toggle("Leave out disabled slides", isOn: o.skipsDisabled).toggleStyle(.ds)
                    }
                }
            }.padding(DS.Space.l)
        }
    }
}
