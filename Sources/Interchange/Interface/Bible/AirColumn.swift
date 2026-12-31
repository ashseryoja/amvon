import SwiftUI
import Core
import Render
import ProFormat

/// What people see, and what they saw before.
struct AirColumn: View {
    @ObservedObject var model: InterchangeModel
    @ObservedObject var bible: BibleModel
    @ObservedObject var screens: Store<ScreenSpec>
    @StateObject private var audience: Part<Bool>
    @StateObject private var shows: Part<Bool>
    init(model m: InterchangeModel, bible: BibleModel) {
        model = m; self.bible = bible; screens = m.ws.screens; let live = m.context.live
        _audience = StateObject(wrappedValue: Part(live) { $0.audienceEnabled }); _shows = StateObject(wrappedValue: Part(live) { $0.slide != nil })
    }
    var body: some View {
        let recent = model.options.recentPassages
        VStack(spacing: 0) {
            VStack(alignment: .leading, spacing: DS.Space.m) {
                if let s = screens.items.first(where: { !$0.isStage }) {
                    OutputPreview(model.context, screenID: s.id).aspectRatio(s.size.width / max(s.size.height, 1), contentMode: .fit).clipShape(.rect(cornerRadius: DS.Radius.m, style: .continuous))
                        .overlay { RoundedRectangle(cornerRadius: DS.Radius.m, style: .continuous).strokeBorder(DS.line) }.accessibilityLabel("Preview of \(s.name)")
                }
                HStack(spacing: DS.Space.s) {
                    Circle().fill(shows.value && audience.value ? DS.live : DS.ink4).frame(width: 7, height: 7)
                    Text(bible.air.map { bible.title($0.spot) } ?? (shows.value ? "Another slide" : "Nothing on the screen")).foregroundStyle(shows.value ? DS.ink : DS.ink3).lineLimit(1)
                    if let a = bible.air, a.parts > 1 { Text("\(a.part) of \(a.parts)").font(DS.small).foregroundStyle(DS.ink3).monospacedDigit().fixedSize() }
                    Spacer(minLength: 0)
                    Button("Clear") { bible.clear() }.buttonStyle(.ds(.outline)).disabled(!shows.value).help("Take the words off the screen")
                }
                Button { bible.editsLook = true } label: { Label("Change the look…", systemImage: "textformat").frame(maxWidth: .infinity) }.buttonStyle(.ds(.outline)).help("Font, size, colour and place of the verse and of the reference")
                if !audience.value { HStack(spacing: DS.Space.s) { Text("People do not see it yet.").foregroundStyle(DS.ink3); Button("Turn on Audience") { model.context.live.audienceEnabled = true }.buttonStyle(.plain).underline().help("Turn the outputs for the audience on") }.font(DS.small) }
            }.padding(DS.Space.l)
            Hairline()
            PanelHeader("History") { if !recent.isEmpty { IconButton("trash", "Clear the history") { bible.forgetHistory() } } }
            if recent.isEmpty { EmptyState("clock", "Nothing shown yet", hint: "Type a book, ⇥ chapter, ⇥ verse, ↩ to the screen.") } else {
                Roll(bible: bible) {
                    LazyVStack(spacing: 0) {
                        ForEach(recent, id: \.self) { r in
                            Text(r).lineLimit(1).dsRow(selected: r == bible.title(bible.spot)).gesture(TapGesture(count: 2).onEnded { if bible.showsOnDoubleClick, bible.open(r) { bible.show() } }).simultaneousGesture(TapGesture().onEnded { bible.click(r, NSEvent.modifierFlags) })
                                .help("Click to choose, double-click to show").accessibilityAddTraits(.isButton).accessibilityAction { if bible.open(r) { bible.show() } }
                        }
                    }.padding(.horizontal, DS.Space.s).padding(.bottom, DS.Space.s)
                }
            }
        }
    }
}
