import SwiftUI
import AppKit
import Core
import Render
import ProFormat

extension Store where Item: Identifiable {
    subscript(id id: Item.ID) -> Item? { items.first { $0.id == id } }
    /// Reads and writes one item. After a deletion it keeps showing the last version and writes nothing.
    func binding(_ item: Item) -> Binding<Item> {
        Binding(get: { self[id: item.id] ?? item }, set: { new in if let i = self.items.firstIndex(where: { $0.id == item.id }) { self.items[i] = new } })
    }
    /// Moves an item in front of another, or to the end.
    func move(_ id: Item.ID, before other: Item.ID?) {
        guard id != other, let from = items.firstIndex(where: { $0.id == id }) else { return }
        var list = items; let item = list.remove(at: from)
        list.insert(item, at: other.flatMap { o in list.firstIndex { $0.id == o } } ?? list.count)
        items = list
    }
}

/// A menu that looks like a field and shows the current choice.
struct Choice<Items: View>: View {
    let title: String, label: String, isEmpty: Bool, items: Items
    init(_ label: String, current: String?, @ViewBuilder items: () -> Items) { self.label = label; title = current ?? "Choose…"; isEmpty = current == nil; self.items = items() }
    var body: some View {
        Menu { items } label: { ChoiceFace(title: title, isEmpty: isEmpty) }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).accessibilityLabel(label).accessibilityValue(title).help(label)
    }
}
struct ChoiceFace: View {
    let title: String, isEmpty: Bool
    var body: some View {
        HStack(spacing: DS.Space.s) {
            Text(title).lineLimit(1).truncationMode(.middle).foregroundStyle(isEmpty ? DS.ink3 : DS.ink); Spacer(minLength: 0)
            Image(systemName: "chevron.up.chevron.down").font(DS.caption).foregroundStyle(DS.ink3)
        }.font(DS.body).padding(.horizontal, DS.Space.m).frame(minHeight: DS.Height.control).background(DS.well, in: .rect(cornerRadius: DS.Radius.s, style: .continuous))
            .overlay { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(DS.line).allowsHitTesting(false) }.contentShape(.rect)
    }
}
/// A switch without a visible name, for rows that already show one.
struct Switch: View {
    let label: String; @Binding var on: Bool
    init(_ label: String, _ on: Binding<Bool>) { self.label = label; _on = on }
    var body: some View { Toggle(isOn: $on) { EmptyView() }.toggleStyle(.ds).fixedSize().accessibilityLabel(label).help(label) }
}
/// A menu item with a tick when it is the current choice.
struct Tick: View {
    let title: String, on: Bool, action: () -> Void
    init(_ title: String, _ on: Bool, action: @escaping () -> Void) { self.title = title; self.on = on; self.action = action }
    var body: some View { Toggle(title, isOn: Binding(get: { on }, set: { _ in action() })) }
}
/// Symbol-only menu, drawn like `IconButton`.
struct IconMenu<Items: View>: View {
    let symbol: String, label: String, items: Items
    @State private var hovering = false
    init(_ symbol: String, _ label: String, @ViewBuilder items: () -> Items) { self.symbol = symbol; self.label = label; self.items = items() }
    var body: some View {
        Menu { items } label: {
            Image(systemName: symbol).font(DS.title).foregroundStyle(hovering ? DS.ink : DS.ink2).frame(width: DS.Height.control, height: DS.Height.control)
                .background(hovering ? DS.hover : .clear, in: .circle).contentShape(.rect)
        }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize().help(label).accessibilityLabel(label).onHover { hovering = $0 }
    }
}

/// Text that is only taken over when typing ends; anything unreadable goes back to what it was.
struct ParsedField<Value: Equatable>: View {
    let label: String, prompt: String, width: CGFloat?, text: (Value) -> String, parse: (String) -> Value?
    @Binding var value: Value
    @State private var typed = ""
    @State private var isWrong = false
    @FocusState private var focused: Bool
    init(_ label: String, value: Binding<Value>, prompt: String = "", width: CGFloat? = 90, text: @escaping (Value) -> String, parse: @escaping (String) -> Value?) {
        self.label = label; _value = value; self.prompt = prompt; self.width = width; self.text = text; self.parse = parse
        _typed = State(initialValue: text(value.wrappedValue))
    }
    var body: some View {
        TextField(prompt, text: $typed).multilineTextAlignment(.trailing).monospacedDigit().focused($focused).dsField().frame(width: width)
            .overlay { if isWrong { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(DS.bad).allowsHitTesting(false) } }
            .onSubmit(commit).onDisappear(perform: commit).onChange(of: focused) { if !focused { commit() } }.onChange(of: value) { if !focused || parse(typed) != value { typed = text(value) } }
            .onChange(of: typed) { isWrong = focused && !typed.isEmpty && parse(typed) == nil }
            .accessibilityLabel(label).help(label)
    }
    private func commit() { if let v = parse(typed), v != value { value = v }; typed = text(value); isWrong = false }
}
struct LengthField: View {
    let label: String; @Binding var seconds: Double
    init(_ label: String, _ s: Binding<Double>) { self.label = label; _seconds = s }
    var body: some View { ParsedField(label, value: $seconds, prompt: "5:00", text: Lengths.text, parse: Lengths.parse).help("\(label): 5:00, 1:30:00, 90s or 5m") }
}
struct NumberField: View {
    let label: String; @Binding var value: Double; let range: ClosedRange<Double>, width: Double, decimals: Int
    init(_ label: String, _ v: Binding<Double>, in range: ClosedRange<Double> = -20000...20000, width: Double = 64, decimals: Int = 1) { self.label = label; _value = v; self.range = range; self.width = width; self.decimals = decimals }
    var body: some View {
        ParsedField(label, value: $value, width: width, text: { $0.formatted(.number.precision(.fractionLength(0...decimals)).grouping(.never).locale(Locale(identifier: "en_US_POSIX"))) },
                    parse: { s in Double(s.replacingOccurrences(of: ",", with: ".").trimmingCharacters(in: .whitespaces)).flatMap { $0.isFinite ? min(range.upperBound, max(range.lowerBound, $0)) : nil } })
    }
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
struct ColorDot: View {
    let label: String; @Binding var color: ProColor
    init(_ label: String, _ c: Binding<ProColor>) { self.label = label; _color = c }
    var body: some View { ColorPicker(label, selection: Binding(get: { color.cg }, set: { if let c = NSColor(cgColor: $0) { color = ProColor(c) } }), supportsOpacity: true).labelsHidden().help(label).accessibilityLabel(label) }
}
extension ProColor { var ui: Color { Color(cgColor: cg) } }

/// Click, then press the keys.
struct ShortcutField: View {
    let tools: LiveTools, entry: String
    @Binding var shortcut: KeyShortcut?
    @State private var recording = false
    @State private var note: String?
    @State private var monitor: Any?
    var body: some View {
        VStack(alignment: .trailing, spacing: DS.Space.xs) {
            HStack(spacing: DS.Space.xs) {
                Button(recording ? "Press the keys…" : shortcut?.title ?? "Add shortcut") { recording ? stop() : start() }.buttonStyle(.ds(.outline)).accessibilityLabel("Keyboard shortcut").accessibilityValue(shortcut?.title ?? "None")
                if shortcut != nil, !recording { IconButton("xmark", "Remove shortcut") { shortcut = nil; note = nil } }
            }
            if let note { Text(note).font(DS.caption).foregroundStyle(DS.warn).multilineTextAlignment(.trailing).fixedSize(horizontal: false, vertical: true) }
        }.onDisappear(perform: stop)
    }
    private func start() {
        note = nil; recording = true; tools.shortcuts.isRecording = true
        monitor = NSEvent.addLocalMonitorForEvents(matching: .keyDown) { e in MainActor.assumeIsolated { take(KeyShortcut(e), escape: e.keyCode == 53) }; return nil }
    }
    private func take(_ s: KeyShortcut, escape: Bool) {
        if escape { stop(); return }
        guard s.isAllowed else { note = "Use ⌘, ⌃ or ⌥ with a key, or a function key."; return }
        if let who = tools.shortcuts.owner(of: s, except: entry) { note = "\(s.title) belongs to “\(who)”."; return }
        shortcut = s; note = nil; stop()
    }
    private func stop() { if let m = monitor { NSEvent.removeMonitor(m) }; monitor = nil; if recording { recording = false; tools.shortcuts.isRecording = false } }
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

struct TransitionFields: View {
    @Binding var transition: Core.Transition
    static func title(_ k: Core.Transition.Kind) -> String {
        switch k { case .cut: "Cut"; case .dissolve: "Dissolve"; case .fadeThroughBlack: "Fade through black"; case .slideLeft: "Slide left"; case .slideRight: "Slide right"; case .slideUp: "Slide up"; case .slideDown: "Slide down"; case .zoom: "Zoom"; case .wipe: "Wipe" }
    }
    var body: some View {
        HStack(spacing: DS.Space.m) {
            Choice("Transition", current: Self.title(transition.kind)) { ForEach(Core.Transition.Kind.allCases, id: \.self) { k in Tick(Self.title(k), k == transition.kind) { transition.kind = k } } }
            if transition.kind != .cut { NumberField("Seconds", $transition.duration, in: 0...10, width: 52); Text("s").foregroundStyle(DS.ink3) }
        }
    }
}
/// A theme slide, chosen by theme. Theme files are read when the menu's owner appears, not on every redraw.
struct ThemeChoice: View {
    let context: AppContext, none: String
    @Binding var theme: ThemeReference?
    @State private var themes: [(name: String, slides: [(id: String, name: String)])] = []
    var body: some View {
        let current = theme.map { t in themes.first { $0.name == t.theme }.map { s in "\(s.name) · \(s.slides.first { $0.id == t.slideID }?.name ?? "missing slide")" } ?? "\(t.theme) (missing)" }
        Choice("Theme slide", current: current ?? none) {
            Tick(none, theme == nil) { theme = nil }
            if !themes.isEmpty { Divider() }
            ForEach(themes, id: \.name) { t in Menu(t.name) { ForEach(t.slides, id: \.id) { s in Tick(s.name, theme == ThemeReference(theme: t.name, slideID: s.id)) { theme = ThemeReference(theme: t.name, slideID: s.id) } } } }
        }.onAppear {
            themes = context.workspace.themeNames().compactMap { n in context.workspace.theme(n).map { t in (n, t.slides.enumerated().map { ($1.id, $1.name.isEmpty ? "Slide \($0 + 1)" : $1.name) }) } }
        }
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
