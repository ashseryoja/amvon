import AppKit
import Core
import ProFormat
import Render
import SwiftUI

struct NameRequest { var title: String, text: String, button: String, hint: String? = nil, action: (String) -> Void }
struct Confirm { var title: String, text: String, button: String, isAlert = false, action: () -> Void }
struct FieldsRequest { var title: String, button: String, fields: [(name: String, value: String)], action: ([String: String]) -> Void }

/// Small questions, asked on a sheet over the main window.
enum Sheet: Identifiable {
    case name(NameRequest), confirm(Confirm), fields(FieldsRequest), advance(Set<String>), hotKey(HotKeyRequest), newPresentation, pick(playlist: UUID, before: UUID?)
    var id: String {
        switch self { case .name(let r): "name \(r.title)"; case .confirm(let r): "confirm \(r.title)"; case .fields(let r): "fields \(r.title)"; case .advance: "advance"; case .hotKey: "key"; case .newPresentation: "new"; case .pick: "pick" }
    }
}
struct HotKeyRequest { var title: String, current: Int?, action: (Int?) -> Void }

struct SheetView: View {
    let sheet: Sheet, model: ShowModel
    var body: some View {
        Group {
            switch sheet {
            case .name(let r): NameSheet(request: r)
            case .confirm(let r): ConfirmSheet(request: r)
            case .fields(let r): FieldsSheet(request: r)
            case .advance(let ids): AdvanceSheet(model: model, ids: ids)
            case .hotKey(let r): HotKeySheet(request: r)
            case .newPresentation: NewPresentationSheet(library: model.library, size: model.options.slideSize)
            case .pick(let list, let before): PickSheet(library: model.library, list: list, before: before)
            }
        }.background(DS.panel).background(DS.bg).tint(DS.ink).foregroundStyle(DS.ink).font(DS.body).toggleStyle(.ds).preferredColorScheme(.dark)
    }
}

/// Title, content, and the two ways out.
private struct Ask<Content: View>: View {
    let title: String, button: String; var width = 340.0, isReady = true, cancels = true
    let action: () -> Void
    @ViewBuilder let content: Content
    @Environment(\.dismiss) private var dismiss
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.xl) {
            Text(title).font(DS.display(15)).fixedSize(horizontal: false, vertical: true)
            content
            HStack(spacing: DS.Space.m) {
                Spacer()
                if cancels { Button("Cancel") { dismiss() }.buttonStyle(.ds()).keyboardShortcut(.cancelAction) }
                Button(button) { dismiss(); action() }.buttonStyle(.ds(.primary)).keyboardShortcut(.defaultAction).disabled(!isReady)
            }
        }.padding(DS.Space.xxl).frame(width: width)
    }
}
struct NameSheet: View {
    let request: NameRequest
    @State private var text: String
    @FocusState private var focused: Bool
    init(request: NameRequest) { self.request = request; _text = State(initialValue: request.text) }
    var body: some View {
        let clean = text.trimmingCharacters(in: .whitespacesAndNewlines)
        Ask(title: request.title, button: request.button, isReady: !clean.isEmpty, action: { request.action(clean) }) {
            VStack(alignment: .leading, spacing: DS.Space.m) {
                TextField("Name", text: $text).dsField().focused($focused)
                if let h = request.hint { Text(h).font(DS.small).foregroundStyle(DS.ink3).fixedSize(horizontal: false, vertical: true) }
            }
        }.onAppear { focused = true }
    }
}
struct ConfirmSheet: View {
    let request: Confirm
    var body: some View {
        Ask(title: request.title, button: request.button, cancels: !request.isAlert, action: request.action) {
            Text(request.text).font(DS.small).foregroundStyle(DS.ink2).fixedSize(horizontal: false, vertical: true)
        }
    }
}
struct FieldsSheet: View {
    let request: FieldsRequest
    @State private var values: [String]
    init(request: FieldsRequest) { self.request = request; _values = State(initialValue: request.fields.map(\.value)) }
    var body: some View {
        Ask(title: request.title, button: request.button, action: { request.action(Dictionary(zip(request.fields.map(\.name), values), uniquingKeysWith: { a, _ in a })) }) {
            VStack(spacing: DS.Space.m) { ForEach(values.indices, id: \.self) { i in Field(request.fields[i].name.capitalized) { TextField("", text: $values[i]).dsField().frame(width: 190) } } }
        }
    }
}
struct AdvanceSheet: View {
    let model: ShowModel, ids: Set<String>
    @State private var seconds = 5.0
    @State private var all: Bool
    @State private var loop = false
    init(model: ShowModel, ids: Set<String>) {
        self.model = model; self.ids = ids
        let known = model.entries.first { ids.contains($0.cueID) }?.info.advance ?? model.entries.lazy.compactMap(\.info.advance).first
        _all = State(initialValue: ids.isEmpty); _seconds = State(initialValue: known?.seconds ?? 5); _loop = State(initialValue: model.entries.last?.info.advance?.target == .first)
    }
    var body: some View {
        Ask(title: "Auto-advance", button: "Apply", action: { model.setAdvance(seconds, all ? nil : ids, loop: loop) }) {
            VStack(alignment: .leading, spacing: DS.Space.m) {
                if !ids.isEmpty { Segments($all, [.init(false, ids.count == 1 ? "This slide" : "\(ids.count) slides"), .init(true, "All slides")]) }
                Field(all ? "Every slide stays for" : "Next slide after") { HStack(spacing: DS.Space.s) { NumberField("Seconds", value: $seconds, in: 0.1...86400, digits: 1).frame(width: 70); Text("s").foregroundStyle(DS.ink3) } }
                Toggle("After the last slide, start again", isOn: $loop)
                Button("Turn off") { model.setAdvance(nil, all ? nil : ids, loop: false); model.sheet = nil }.buttonStyle(.ds(.outline))
            }
        }
    }
}
/// Waits for one key.
struct HotKeySheet: View {
    let request: HotKeyRequest
    @State private var code: Int?
    init(request: HotKeyRequest) { self.request = request; _code = State(initialValue: request.current) }
    var body: some View {
        Ask(title: request.title, button: "Set key", action: { request.action(code) }) {
            HStack(spacing: DS.Space.l) {
                Text(code.flatMap(ProKey.name) ?? "–").font(DS.digits(34)).frame(width: 64, height: 64).background(DS.raised, in: .rect(cornerRadius: DS.Radius.m))
                VStack(alignment: .leading, spacing: DS.Space.s) {
                    Text("Press a letter or a digit").foregroundStyle(DS.ink2)
                    if code != nil { Button("Remove key") { code = nil }.buttonStyle(.ds(.outline)) }
                }
            }.background(KeyCatcher { code = $0 })
        }
    }
    private struct KeyCatcher: NSViewRepresentable {
        let take: (Int) -> Void
        final class Catcher: NSView {
            var take: (Int) -> Void = { _ in }
            override var acceptsFirstResponder: Bool { true }
            override func viewDidMoveToWindow() { DispatchQueue.main.async { [weak self] in self?.window?.makeFirstResponder(self) } }
            override func keyDown(with e: NSEvent) { if let k = (ShowKeys.letters[e.keyCode] ?? ShowKeys.digits[e.keyCode]).flatMap(ProKey.code) { take(k) } else { super.keyDown(with: e) } }
        }
        func makeNSView(context: Context) -> Catcher { let v = Catcher(); v.take = take; return v }
        func updateNSView(_ v: Catcher, context: Context) { v.take = take }
    }
}

/// Usual canvas sizes, for menus.
enum SlideSizes {
    static let all: [(String, ProSize)] = [("1920 × 1080 (16:9)", .init(1920, 1080)), ("3840 × 2160 (16:9)", .init(3840, 2160)), ("1280 × 720 (16:9)", .init(1280, 720)), ("1920 × 1200 (16:10)", .init(1920, 1200)), ("1024 × 768 (4:3)", .init(1024, 768)), ("1080 × 1920 (9:16)", .init(1080, 1920))]
    static func title(_ s: ProSize) -> String { all.first { $0.1 == s }?.0 ?? "\(Int(s.width)) × \(Int(s.height))" }
}
struct SizePicker: View {
    @Binding var size: ProSize
    @State private var isCustom = false
    var body: some View {
        let own = isCustom || !SlideSizes.all.contains { $0.1 == size }
        HStack(spacing: DS.Space.s) {
            DropMenu(own ? "Custom" : SlideSizes.title(size)) { ForEach(SlideSizes.all, id: \.0) { s in Button(s.0) { isCustom = false; size = s.1 } }; Divider(); Button("Custom") { isCustom = true } }
            if own { NumberField("Width", value: $size.width, in: 16...16384).frame(width: 64); Text("×").foregroundStyle(DS.ink3); NumberField("Height", value: $size.height, in: 16...16384).frame(width: 64) }
        }
    }
}
/// Takes a number as it is typed, with a point or a comma, so that a button pressed right after sees it.
struct NumberField: View {
    let name: String, range: ClosedRange<Double>, digits: Int
    @Binding var value: Double
    @State private var text: String
    @FocusState private var focused: Bool
    init(_ name: String, value: Binding<Double>, in range: ClosedRange<Double>, digits: Int = 0) { self.name = name; _value = value; self.range = range; self.digits = digits; _text = State(initialValue: Self.show(value.wrappedValue, digits)) }
    private static func show(_ v: Double, _ digits: Int) -> String { v.formatted(.number.grouping(.never).precision(.fractionLength(0...digits))) }
    var body: some View {
        TextField(name, text: $text).dsField().multilineTextAlignment(.trailing).focused($focused).accessibilityLabel(name)
            .onChange(of: text) { if let v = Double(text.replacingOccurrences(of: ",", with: ".").trimmingCharacters(in: .whitespaces)), v.isFinite { let scale = pow(10, Double(digits)); value = min(max((v * scale).rounded() / scale, range.lowerBound), range.upperBound) } }
            .onChange(of: value) { if !focused { text = Self.show(value, digits) } }
            .onChange(of: focused) { if !focused { text = Self.show(value, digits) } }
    }
}
struct NewPresentationSheet: View {
    @ObservedObject var library: LibraryModel
    @State var size: ProSize
    @State private var name = ""
    @State private var target: URL?
    @FocusState private var focused: Bool
    var body: some View {
        let to = library.libraries.first { $0.url == target } ?? library.targetLibrary
        Ask(title: "New presentation", button: "Create", width: 440, isReady: !name.trimmingCharacters(in: .whitespaces).isEmpty && to != nil, action: { if let to { library.create(name, in: to, size: size) } }) {
            VStack(spacing: DS.Space.m) {
                TextField("Name", text: $name).dsField().focused($focused)
                Field("Library") { DropMenu(to?.name ?? "None") { ForEach(library.libraries) { l in Button(l.name) { target = l.url } } } }
                Field("Slide size") { SizePicker(size: $size) }
            }
        }.onAppear { focused = true }
    }
}
/// Finds presentations to put into a playlist. Stays open so that several can be added one after another.
struct PickSheet: View {
    @ObservedObject var library: LibraryModel
    let list: UUID, before: UUID?
    @State private var query = ""
    @State private var found: [SearchHit] = []
    @State private var added: [URL] = []
    @FocusState private var focused: Bool
    @Environment(\.dismiss) private var dismiss
    var body: some View {
        VStack(spacing: DS.Space.l) {
            HStack { Text("Add to “\(library.playlist(list)?.name ?? "")”").font(DS.display(15)).lineLimit(1); Spacer() }
            TextField("Search songs and words", text: $query).dsField().focused($focused)
            ScrollView { LazyVStack(spacing: 2) { ForEach(rows, id: \.self) { u in
                Button { library.insert([u], in: list, before: before); added.append(u) } label: {
                    HStack { Text(u.deletingPathExtension().lastPathComponent).lineLimit(1); Spacer(); Image(systemName: added.contains(u) ? "checkmark" : "plus").foregroundStyle(added.contains(u) ? DS.good : DS.ink3) }.dsRow()
                }.buttonStyle(.plain)
            } } }
            HStack { Text(added.isEmpty ? "" : "\(added.count) added").foregroundStyle(DS.ink3); Spacer(); Button("Done") { dismiss() }.buttonStyle(.ds(.primary)).keyboardShortcut(.cancelAction) }
        }.padding(DS.Space.xxl).frame(width: 440, height: 480).onAppear { focused = true }
            .task(id: query) { found = query.isEmpty ? [] : await library.index.search(query) }
    }
    private var rows: [URL] { query.isEmpty ? library.allPresentations : found.map(\.url) }
}

// MARK: Small parts the design system does not have yet
/// A menu that looks like the other controls: current value and a small arrow.
struct DropMenu<Content: View>: View {
    let title: String, symbol: String?, content: Content
    init(_ title: String, symbol: String? = nil, @ViewBuilder content: () -> Content) { self.title = title; self.symbol = symbol; self.content = content() }
    var body: some View {
        Menu { content } label: {
            HStack(spacing: DS.Space.s) {
                if let symbol { Image(systemName: symbol).font(DS.caption) }
                if !title.isEmpty { Text(title).font(DS.small).lineLimit(1) }
                Image(systemName: "chevron.down").font(DS.text(8, .medium)).foregroundStyle(DS.ink3)
            }.foregroundStyle(DS.ink2).padding(.horizontal, DS.Space.l).frame(height: DS.Height.control).background(DS.raised, in: .capsule).contentShape(.capsule)
        }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize()
    }
}
/// A key as it is printed on the keyboard.
struct KeyBadge: View {
    let key: String
    var body: some View { Text(key).font(DS.caption.weight(.medium)).foregroundStyle(DS.ink2).frame(minWidth: 16, minHeight: 16).padding(.horizontal, 2).overlay { RoundedRectangle(cornerRadius: DS.Radius.s / 2, style: .continuous).strokeBorder(DS.line2) }.accessibilityLabel("Key \(key)") }
}
extension ProColor { var ui: Color { Color(.sRGB, red: r, green: g, blue: b, opacity: a) } }
/// A round colour sample for menus, which draw no SwiftUI shapes.
@MainActor func swatch(_ c: ProColor?) -> Image {
    Image(nsImage: NSImage(size: NSSize(width: 12, height: 12), flipped: false) { r in (c?.ns ?? .gray).setFill(); NSBezierPath(ovalIn: r.insetBy(dx: 1, dy: 1)).fill(); return true })
}
