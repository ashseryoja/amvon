import SwiftUI
import AppKit
import Core
import Render
import ProFormat

/// `Amvon --gallery`: the shell filled with sample content. A living reference for docs/DESIGN.md; never part of normal runs.
@MainActor enum Gallery {
    static func install(_ ui: UIRegistry) {
        ui.add(.mode, id: "show", title: "Show", symbol: "play.fill", order: 1) { Slides() }
        ui.add(.mode, id: "edit", title: "Edit", symbol: "pencil", order: 2) { EmptyState("pencil", "Nothing to edit", hint: "Choose a presentation in the library.") { Button("Open library") {}.buttonStyle(.ds(.outline)) } }
        ui.add(.mode, id: "reflow", title: "Reflow", symbol: "text.alignleft", order: 3) { EmptyState("text.alignleft", "No text yet", hint: "Paste lyrics to split them into slides.") }
        ui.add(.sidebar, id: "library", title: "Library", symbol: "books.vertical", order: 1) { Rows(title: "Library", detail: "128", items: ["Morning light", "Open the gates", "River song", "Quiet harbour", "Seventh hour"], selected: 1, symbol: "music.note") }
        ui.add(.sidebar, id: "playlists", title: "Playlists", symbol: "list.bullet", order: 2) { Rows(title: "Playlists", detail: nil, items: ["Sunday, 10:00", "Rehearsal", "Youth evening"], selected: 0, symbol: "list.bullet") }
        ui.add(.bottom, id: "media", title: "Media", symbol: "photo") { EmptyState("photo.on.rectangle", "Media bin", hint: "Drop pictures and videos here.") { Button("Import…") {}.buttonStyle(.ds(.primary)) } }
        ui.add(.preview, id: "preview", title: "Preview", symbol: "tv") { Preview() }
        ui.add(.tool, id: "timers", title: "Timers", symbol: "timer") { Timers() }
        for (i, t) in [("Messages", "text.bubble"), ("Props", "square.on.square"), ("Macros", "bolt"), ("Audio", "music.note.list")].enumerated() { ui.add(.tool, id: t.0, title: t.0, symbol: t.1, order: 200 + i) { EmptyState(t.1, t.0, hint: "Sample panel.") } }
        ui.add(.window, id: "looks", title: "Looks", symbol: "square.grid.3x3") { Controls() }
        ui.add(.settings, id: "general", title: "General", symbol: "slider.horizontal.3") { Controls() }
        ui.tool = "timers"
    }
    struct Rows: View {
        let title: String, detail: String?, items: [String], selected: Int, symbol: String
        var body: some View {
            VStack(spacing: 0) {
                PanelHeader(title, detail: detail) { IconButton("magnifyingglass", "Search") {}; IconButton("plus", "Add") {} }
                ScrollView { VStack(spacing: 2) { ForEach(items.indices, id: \.self) { i in HStack { Image(systemName: symbol).font(DS.small).foregroundStyle(DS.ink3).frame(width: 16); Text(items[i]) }.dsRow(selected: i == selected) } }.padding(.horizontal, DS.Space.s) }
            }
        }
    }
    struct Slides: View {
        var body: some View {
            VStack(spacing: 0) {
                PanelHeader("Open the gates", detail: "12 slides") { Chip("Verse 1", color: Color(red: 0.13, green: 0.55, blue: 0.6)); Chip("Chorus", color: Color(red: 0.82, green: 0.42, blue: 0.2)); IconButton("square.grid.2x2", "Grid", active: true) {}; IconButton("list.bullet", "List") {} }
                ScrollView { LazyVGrid(columns: [GridItem(.adaptive(minimum: 190), spacing: 12)], spacing: 12) { ForEach(0..<12) { i in
                    VStack(spacing: 0) {
                        SlideThumbnail(slide(i), width: 240)
                        HStack(spacing: 6) { Circle().fill(i < 4 ? Color(red: 0.13, green: 0.55, blue: 0.6) : Color(red: 0.82, green: 0.42, blue: 0.2)).frame(width: 6, height: 6); Text("\(i + 1)").monospacedDigit().foregroundStyle(DS.ink); if i == 0 || i == 4 { Text(i == 0 ? "Verse 1" : "Chorus") }; Spacer(); if i == 2 { Text("LIVE").foregroundStyle(DS.live) } }.font(DS.caption).foregroundStyle(DS.ink3).padding(.horizontal, 8).frame(height: 24)
                    }.dsCard(selected: i == 3, live: i == 2)
                } }.padding(12) }
            }
        }
        func slide(_ i: Int) -> ProSlide {
            var s = ProSlide(size: ProSize(1920, 1080))
            s.elements = [ProElement(name: "Original", frame: ProRect(120, 340, 1680, 400), rtf: NSAttributedString(string: "Sample line \(i + 1)\nand its second line", attributes: RichText.attributes(font: "Helvetica Neue", size: 110, color: .white)).rtfData)]
            return s
        }
    }
    struct Preview: View {
        var body: some View {
            VStack(spacing: DS.Space.m) {
                RoundedRectangle(cornerRadius: DS.Radius.m).fill(.black).aspectRatio(16 / 9, contentMode: .fit).overlay { Text("Sample line 3").font(DS.title) }.overlay { RoundedRectangle(cornerRadius: DS.Radius.m).strokeBorder(DS.line) }
                HStack(spacing: 2) { ForEach([("textformat", "Clear slide"), ("photo", "Clear media"), ("square.on.square", "Clear props"), ("text.bubble", "Clear messages"), ("speaker.wave.2", "Clear audio")], id: \.0) { s in IconButton(s.0, s.1) {} }; Spacer(); Button("Clear all") {}.buttonStyle(.ds(.outline)) }
            }.padding(DS.Space.m)
        }
    }
    struct Timers: View {
        @State private var on = true; @State private var level = 0.6
        var body: some View {
            VStack(spacing: 0) {
                PanelHeader("Timers") { IconButton("plus", "Add timer") {} }
                VStack(spacing: DS.Space.m) {
                    ForEach([("Service start", "12:40", true), ("Sermon", "35:00", false)], id: \.0) { t in
                        HStack { VStack(alignment: .leading, spacing: 2) { Text(t.0).font(DS.small).foregroundStyle(DS.ink3); Text(t.1).font(DS.digits(26)) }; Spacer(); IconButton(t.2 ? "pause.fill" : "play.fill", t.2 ? "Pause" : "Start", active: t.2) {}; IconButton("arrow.counterclockwise", "Reset") {} }.padding(DS.Space.l).dsCard()
                    }
                    Toggle("Allow overrun", isOn: $on).toggleStyle(.ds); Field("Volume") { SlimSlider("Volume", value: $level).frame(width: 130) }
                }.padding(DS.Space.l)
                Spacer()
            }
        }
    }
    struct Controls: View {
        @State private var name = "Main screen"; @State private var mode = 1; @State private var on = true; @State private var v = 0.4
        var body: some View {
            VStack(alignment: .leading, spacing: DS.Space.l) {
                SectionLabel("Controls")
                Field("Name") { TextField("Name", text: $name).dsField().frame(width: 220) }
                Field("Layout") { Segments($mode, [.init(0, "Single"), .init(1, "Mirror"), .init(2, "Grid")]) }
                Toggle("Keep the display awake", isOn: $on).toggleStyle(.ds)
                Field("Opacity") { SlimSlider("Opacity", value: $v).frame(width: 220) }
                Hairline()
                HStack { Button("Delete") {}.buttonStyle(.ds(.danger)); Spacer(); Button("Cancel") {}.buttonStyle(.ds()); Button("Duplicate") {}.buttonStyle(.ds(.outline)); Button("Save") {}.buttonStyle(.ds(.primary)) }
                Spacer(minLength: 0)
            }.padding(DS.Space.xl)
        }
    }
}
