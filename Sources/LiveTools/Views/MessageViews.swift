import SwiftUI
import AppKit
import Core
import Render
import ProFormat

struct MessagesPanel: View {
    let tools: LiveTools
    @ObservedObject private var store: Store<MessageSpec>
    @StateObject private var shown: Part<Int>
    init(_ t: LiveTools) { tools = t; store = t.context.workspace.messages; _shown = StateObject(wrappedValue: Part(t.context.live) { $0.messages.count }) }
    var body: some View {
        VStack(spacing: 0) {
            PanelHeader("Messages") {
                if shown.value > 1 { IconButton("xmark.circle", "Hide all messages") { tools.context.commands.run(.clear(.messages)) } }
                IconButton("plus", "Add message") { tools.router.edit(.messages, tools.addMessage().uuidString) }
            }
            if store.items.isEmpty { EmptyState("text.bubble", "No messages yet", hint: "Short notes over the slides, for example a car that blocks the exit.") { Button("Add message") { tools.router.edit(.messages, tools.addMessage().uuidString) }.buttonStyle(.ds(.primary)) } }
            else {
                ScrollView { LazyVStack(spacing: DS.Space.m) { ForEach(store.items) { m in
                    MessageCard(tools: tools, settings: tools.settings, live: tools.context.live, engine: tools.engine, spec: m).reorderable("message", m.id.uuidString) { id in UUID(uuidString: id).map { store.move($0, before: m.id) } }
                } }.padding(DS.Space.m) }
            }
        }
    }
}
struct MessageCard: View {
    let tools: LiveTools
    @ObservedObject var settings: LiveToolsSettings
    @ObservedObject var live: LiveState
    @ObservedObject var engine: LiveEngine
    let spec: MessageSpec
    var body: some View {
        let shown = live.messages.first { $0.id == spec.id }, fields = Template.fields(spec.template), values = settings.options(spec.id).values
        let stale = shown.map { s in fields.contains { s.tokens[$0] ?? "" != values[$0] ?? "" } } ?? false
        VStack(alignment: .leading, spacing: DS.Space.m) {
            HStack(alignment: .top, spacing: DS.Space.m) {
                VStack(alignment: .leading, spacing: DS.Space.xs) {
                    Text(spec.name).font(DS.strong).lineLimit(1)
                    Text(spec.template.isEmpty ? "No text yet" : Template.preview(spec.template, values: values, timerText: live.timerText, now: Date())).font(DS.small).foregroundStyle(DS.ink3).lineLimit(2)
                }
                Spacer(minLength: 0)
                if stale { Button("Update", action: show).buttonStyle(.ds(.outline)).help("Show the new text") }
                Button(shown == nil ? "Show" : "Hide") { if shown == nil { show() } else { tools.context.commands.run(.hideMessage(spec.id)) } }.buttonStyle(.ds(shown == nil ? .outline : .live)).disabled(spec.template.isEmpty && shown == nil).accessibilityLabel("\(shown == nil ? "Show" : "Hide") \(spec.name)")
            }
            ForEach(fields, id: \.self) { f in
                HStack(spacing: DS.Space.m) {
                    Text(f).font(DS.small).foregroundStyle(DS.ink3).lineLimit(1).frame(maxWidth: 90, alignment: .leading).fixedSize(horizontal: true, vertical: false)
                    TextField("", text: Binding(get: { settings.options(spec.id).values[f] ?? "" }, set: { var o = settings.options(spec.id); o.values[f] = $0; settings.setOptions(o, for: spec.id) })).onSubmit(show).dsField().accessibilityLabel(f)
                }
            }
            if shown != nil, engine.deadlines[spec.id] != nil, let s = spec.autoClearAfter { Text("Hides by itself after \(Lengths.text(s))").font(DS.caption).foregroundStyle(DS.ink3) }
        }.padding(DS.Space.l).dsCard(live: shown != nil).contentShape(.rect)
            .contextMenu {
                Button("Edit…") { tools.router.edit(.messages, spec.id.uuidString) }; Button("Duplicate") { tools.duplicate(.messages, spec.id.uuidString) }
                Divider(); Button("Delete…") { tools.router.deleting = .init(section: .messages, id: spec.id.uuidString) }
            }
    }
    private func show() { tools.context.commands.run(.message(spec.id, tokens: settings.options(spec.id).values)) }
}

struct MessageEditor: View {
    let tools: LiveTools
    @ObservedObject var settings: LiveToolsSettings
    @ObservedObject var timers: Store<TimerSpec>
    @ObservedObject var live: LiveState
    @Binding var spec: MessageSpec
    @State private var typed = ""
    @StateObject private var cursor = TextCursor()
    @State private var naming = false
    @State private var field = ""
    var body: some View {
        let options = Binding(get: { settings.options(spec.id) }, set: { settings.setOptions($0, for: spec.id) })
        VStack(alignment: .leading, spacing: DS.Space.m) {
            preview
            Field("Name") { TextField("Name", text: $spec.name).dsField().frame(width: 260) }
            HStack {
                SectionLabel("Text")
                Menu { insertItems } label: { Label("Insert", systemImage: "plus").font(DS.strong).padding(.horizontal, DS.Space.m).frame(minHeight: DS.Height.control).contentShape(.rect) }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize().help("Insert a text field, a timer or the time")
            }.padding(.top, DS.Space.l)
            TokenEditor(text: $typed, cursor: cursor).frame(height: 96).background(DS.well, in: .rect(cornerRadius: DS.Radius.s, style: .continuous))
                .overlay { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(DS.line).allowsHitTesting(false) }
            ForEach(lost, id: \.self) { Label("There is no timer called “\($0)”", systemImage: "exclamationmark.triangle").font(DS.small).foregroundStyle(DS.warn) }
            ForEach(Template.fields(spec.template).filter { !$0.lowercased().hasPrefix("timer:") }, id: \.self) { f in
                Field(f) { TextField("Filled in before showing", text: Binding(get: { options.wrappedValue.values[f] ?? "" }, set: { options.wrappedValue.values[f] = $0 })).dsField().frame(width: 260) }
            }
            SectionLabel("Showing").padding(.top, DS.Space.l)
            Field("Look") { ThemeChoice(context: tools.context, none: "Bar at the bottom", theme: $spec.themeSlide).frame(width: 260) }
            OptionalLength("Hide by itself", $spec.autoClearAfter)
            if !Template.timers(spec.template).isEmpty { Toggle("Start its timers when shown", isOn: options.startsTimers).toggleStyle(.ds).frame(minHeight: DS.Height.control) }
        }.editorPage()
            .onAppear { typed = Template.shown(spec.template, timers.items) }
            .onChange(of: typed) { let s = Template.stored(typed, timers.items); if s != spec.template { spec.template = s } }
            .onChange(of: spec.template) { if Template.stored(typed, timers.items) != spec.template { typed = Template.shown(spec.template, timers.items) } }
            .alert("Text to fill in", isPresented: $naming) {
                TextField("Name, for example Car number", text: $field); Button("Cancel", role: .cancel) {}
                Button("Insert") { let f = field.replacingOccurrences(of: "[{}\\n:]", with: "", options: .regularExpression).trimmingCharacters(in: .whitespaces); if !f.isEmpty { cursor.insert("{\(f)}") } }
            } message: { Text("You type its value each time before showing the message.") }
    }
    private var lost: [String] { Template.fields(spec.template).filter { $0.lowercased().hasPrefix("timer:") }.map { String($0.dropFirst(6)).trimmingCharacters(in: .whitespaces) } }
    @ViewBuilder private var insertItems: some View {
        Button("Text to fill in…") { field = ""; naming = true }
        Menu("Timer") {
            ForEach(Template.names(timers.items), id: \.id) { t in Button(t.name) { cursor.insert("{timer: \(t.name)}") } }
            if timers.items.isEmpty { Text("No timers yet") }
        }
        Divider()
        Button("Clock") { cursor.insert("{clock}") }; Button("Clock with seconds") { cursor.insert("{clock with seconds}") }; Button("Date") { cursor.insert("{date}") }
    }
    @ViewBuilder private var preview: some View {
        let o = settings.options(spec.id), empty = Dictionary(uniqueKeysWithValues: Template.fields(spec.template).map { ($0, o.values[$0].flatMap { $0.isEmpty ? nil : $0 } ?? "‹\($0)›") })
        let clocks = [Template.clockSecondsKey: Template.seconds.string(from: Date()), Template.dateKey: Template.date.string(from: Date())]
        if let s = LiveValues(tools.context).slide(for: LiveMessage(id: spec.id, tokens: empty.merging(clocks) { $1 })) { SlideThumbnail(s, width: 480).dsCard(live: live.messages.contains { $0.id == spec.id }).frame(maxWidth: 480).frame(maxWidth: .infinity) }
    }
}

/// Lets menus insert text where the cursor is.
@MainActor final class TextCursor: ObservableObject {
    weak var view: NSTextView?
    func insert(_ s: String) { guard let v = view else { return }; v.window?.makeFirstResponder(v); v.insertText(s, replacementRange: v.selectedRange()) }
}
/// Plain text whose `{tokens}` stand out.
struct TokenEditor: NSViewRepresentable {
    @Binding var text: String
    let cursor: TextCursor
    func makeNSView(context c: Context) -> NSScrollView {
        let s = NSTextView.scrollableTextView(), v = s.documentView as! NSTextView
        s.drawsBackground = false; s.hasVerticalScroller = false; s.borderType = .noBorder
        v.drawsBackground = false; v.isRichText = false; v.allowsUndo = true; v.delegate = c.coordinator; v.textContainerInset = NSSize(width: 6, height: 8); v.insertionPointColor = .white
        v.isAutomaticQuoteSubstitutionEnabled = false; v.isAutomaticDashSubstitutionEnabled = false; v.isAutomaticTextReplacementEnabled = false; v.setAccessibilityLabel("Message text")
        cursor.view = v; v.string = text; Coordinator.paint(v)
        return s
    }
    func updateNSView(_ s: NSScrollView, context c: Context) {
        c.coordinator.parent = self
        guard let v = s.documentView as? NSTextView, v.string != text else { return }
        v.string = text; Coordinator.paint(v)
    }
    func makeCoordinator() -> Coordinator { Coordinator(self) }
    @MainActor final class Coordinator: NSObject, NSTextViewDelegate {
        var parent: TokenEditor
        init(_ p: TokenEditor) { parent = p }
        func textDidChange(_ n: Notification) { guard let v = n.object as? NSTextView else { return }; Self.paint(v); if parent.text != v.string { parent.text = v.string } }
        /// `DS.body` for AppKit, which cannot take a SwiftUI font.
        private static let plain: [NSAttributedString.Key: Any] = [.font: NSFont(name: "Garet-Book", size: 13) ?? .systemFont(ofSize: 13, weight: .regular, width: NSFont.Width(0.09)), .foregroundColor: NSColor(DS.ink2)]
        static func paint(_ v: NSTextView) {
            guard let st = v.textStorage else { return }
            let all = NSRange(location: 0, length: st.length)
            st.setAttributes(plain, range: all)
            (v.string as NSString).enumerateTokens { st.addAttributes([.foregroundColor: NSColor(DS.ink), .backgroundColor: NSColor(DS.selected)], range: $0) }
            v.typingAttributes = plain
        }
    }
}
private extension NSString {
    func enumerateTokens(_ f: (NSRange) -> Void) {
        guard let r = try? NSRegularExpression(pattern: "\\{[^{}\\n]+\\}") else { return }
        r.matches(in: self as String, range: NSRange(location: 0, length: length)).forEach { f($0.range) }
    }
}
