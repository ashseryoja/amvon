import SwiftUI
import AppKit
import Core
import Render
import ProFormat



struct LengthField: View {
    let label: String; @Binding var seconds: Double
    init(_ label: String, _ s: Binding<Double>) { self.label = label; _seconds = s }
    var body: some View { ValueField(label, $seconds, prompt: "5:00", help: "\(label): 5:00, 1:30:00, 90s or 5m", width: 90, step: { max(0, $0 + $1 * 10) }, text: Lengths.text, parse: Lengths.parse) }
}
/// A switch with a length beside it: off, or after this long.
struct OptionalLength: View {
    let title: String, suggested: Double; @Binding var seconds: Double?
    init(_ title: String, _ s: Binding<Double?>, suggested: Double = 10) { self.title = title; _seconds = s; self.suggested = suggested }
    var body: some View {
        HStack(spacing: DS.Space.m) {
            Toggle(title, isOn: Binding(get: { seconds != nil }, set: { seconds = $0 ? suggested : nil })).toggleStyle(.ds)
            if let s = seconds { LengthField("\(title) after", Binding(get: { s }, set: { seconds = max(1, $0) })) }
        }.frame(minHeight: DS.Height.control)
    }
}

enum Symbols {
    static let all: [String] = [
        "bolt", "bolt.fill", "sparkles", "star.fill", "heart.fill", "flame", "sun.max", "sunrise", "sunset", "moon", "moon.stars", "cloud", "snowflake", "leaf", "drop",
        "play.fill", "pause.fill", "stop.fill", "forward.fill", "backward.fill", "record.circle", "repeat", "shuffle", "timer", "clock", "hourglass", "bell", "calendar",
        "music.note", "music.mic", "mic", "mic.fill", "guitars", "pianokeys", "speaker.wave.2", "speaker.slash", "headphones", "waveform", "metronome",
        "person.fill", "person.2.fill", "person.3.fill", "person.wave.2", "figure.stand", "figure.2.and.child.holdinghands", "hands.clap", "hand.raised", "hand.wave",
        "tv", "display", "display.2", "rectangle.on.rectangle", "rectangle.split.2x1", "square.grid.3x3", "square.stack.3d.up", "photo", "photo.on.rectangle", "film", "video", "camera", "lightbulb", "lightbulb.slash", "theatermasks",
        "text.bubble", "text.alignleft", "textformat", "quote.opening", "book", "book.closed", "books.vertical", "newspaper", "megaphone", "envelope", "phone", "wifi", "network",
        "xmark.circle", "xmark.circle.fill", "xmark", "eraser", "trash", "eye", "eye.slash", "circle.slash", "checkmark.circle", "exclamationmark.triangle", "questionmark.circle", "info.circle",
        "house", "door.left.hand.open", "cup.and.saucer", "fork.knife", "gift", "car", "bus", "airplane", "mappin", "flag", "flag.checkered", "1.circle", "2.circle", "3.circle", "4.circle", "5.circle",
    ].filter(exists)
    static func exists(_ s: String) -> Bool { NSImage(systemSymbolName: s, accessibilityDescription: nil) != nil }
}
struct SymbolField: View {
    @Binding var symbol: String
    var color: Color = DS.ink
    @State private var open = false
    var body: some View {
        Button { open = true } label: { HStack(spacing: DS.Space.m) { Image(systemName: Symbols.exists(symbol) ? symbol : "bolt").foregroundStyle(color); Text("Change…") } }.buttonStyle(.ds(.outline)).accessibilityLabel("Symbol").accessibilityValue(symbol)
            .popover(isPresented: $open, arrowEdge: .bottom) { SymbolGrid(symbol: $symbol) { open = false } }
    }
}
struct SymbolGrid: View {
    @Binding var symbol: String
    let done: () -> Void
    @State private var search = ""
    var body: some View {
        let q = search.trimmingCharacters(in: .whitespaces).lowercased(), hits = q.isEmpty ? Symbols.all : Symbols.all.filter { $0.contains(q) } + (Symbols.exists(q) && !Symbols.all.contains(q) ? [q] : [])
        VStack(spacing: DS.Space.m) {
            TextField("Search, or any SF Symbols name", text: $search).dsField()
            ScrollView {
                LazyVGrid(columns: Array(repeating: GridItem(.fixed(DS.Height.row), spacing: DS.Space.xs), count: 8), spacing: DS.Space.xs) { ForEach(hits, id: \.self) { s in IconButton(s, s, active: s == symbol, size: DS.Height.row) { symbol = s; done() } } }
                if hits.isEmpty { Text("No symbol has this name").font(DS.small).foregroundStyle(DS.ink3).padding(DS.Space.xl) }
            }.frame(height: 260)
        }.padding(DS.Space.l).frame(width: 330).background(DS.panel).foregroundStyle(DS.ink)
    }
}

/// Which collection an item is in, with room for a new one.
struct CollectionChoice: View {
    @Binding var collection: String
    let known: [String]
    @State private var naming = false
    @State private var name = ""
    var body: some View {
        Choice("Collection", current: collection) {
            ForEach(known, id: \.self) { c in Tick(c, c == collection) { collection = c } }
            Divider(); Button("New collection…") { name = ""; naming = true }
        }.alert("New collection", isPresented: $naming) {
            TextField("Name", text: $name); Button("Cancel", role: .cancel) {}
            Button("Create") { let n = name.trimmingCharacters(in: .whitespacesAndNewlines); if !n.isEmpty { collection = n } }
        }
    }
}
enum Collections {
    /// The user's order first, then any others as they come.
    static func names(_ used: [String], order: [String]) -> [String] {
        var out = order; for c in used where !out.contains(c) { out.append(c) }
        return out.isEmpty ? ["Default"] : out
    }
}

/// Lets items be dragged into a new order. The line shows where the item will land.
struct Reorderable: ViewModifier {
    let kind: String, id: String, move: (String) -> Void
    @State private var over = false
    func body(content: Content) -> some View {
        content.draggable("\(kind)|\(id)").overlay(alignment: .top) { if over { Capsule().fill(.white).frame(height: 2).offset(y: -2) } }
            .dropDestination(for: String.self) { items, _ in
                guard let s = items.first, s.hasPrefix(kind + "|") else { return false }
                move(String(s.dropFirst(kind.count + 1))); return true
            } isTargeted: { over = $0 }
    }
}
extension View {
    func reorderable(_ kind: String, _ id: String, move: @escaping (String) -> Void) -> some View { modifier(Reorderable(kind: kind, id: id, move: move)) }
    /// An editor page: a scrolling column of fields.
    func editorPage() -> some View { padding(DS.Space.xl).frame(maxWidth: 560, alignment: .leading).frame(maxWidth: .infinity) }
}
