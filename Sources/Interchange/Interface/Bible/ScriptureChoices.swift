import SwiftUI
import Core
import Render
import ProFormat

/// How verses are put on slides, over the page.
struct ScriptureChoices: View {
    @ObservedObject var model: InterchangeModel
    @ObservedObject var bible: BibleModel
    var changeLook: () -> Void = {}
    var body: some View {
        let o = bible.options, own = bible.look.isOwn
        VStack(spacing: DS.Space.s) {
            if let s = bible.sample { SlideThumbnail(s, width: 376).clipShape(.rect(cornerRadius: DS.Radius.m, style: .continuous)).overlay { RoundedRectangle(cornerRadius: DS.Radius.m, style: .continuous).strokeBorder(DS.line) }.padding(.bottom, DS.Space.xs).accessibilityLabel("How the chosen verse will look") }
            Field("Verses per slide") { CountField("Verses per slide", bible.bind(\.versesPerSlide), in: 1...12) }
            Field("Divide verses longer than") { CountField("Letters a slide takes before a verse is divided", bible.bind(\.longest), in: 20...1000, step: 20, zero: "Never", caption: "letters", width: 124) }
            Toggle("Verse numbers", isOn: bible.bind(\.numbers)).toggleStyle(.ds).frame(minHeight: DS.Height.control)
            Toggle("Each verse on a new line", isOn: bible.bind(\.newLines)).toggleStyle(.ds).frame(minHeight: DS.Height.control)
            Hairline().padding(.vertical, DS.Space.xs)
            if own { Toggle("Reference", isOn: Binding { o.reference != .none } set: { bible.bind(\.reference).wrappedValue = $0 ? .box : .none }).toggleStyle(.ds).frame(minHeight: DS.Height.control) } else {
                Field("Reference") { Choice("Reference", bible.bind(\.reference), ScriptureOptions.Reference.allCases.map { ($0, $0.title) }, look: .pill).fixedSize() }
            }
            if o.reference != .none { Toggle("Name of the translation", isOn: bible.bind(\.addsTranslation)).toggleStyle(.ds).frame(minHeight: DS.Height.control) }
            if bible.second != nil { Field("Two texts") { Segments(bible.bind(\.sideBySide), [.init(false, "One above other"), .init(true, "Side by side")]) } }
            Hairline().padding(.vertical, DS.Space.xs)
            Field("Look") { Button(own ? "Own look…" : "Style of the screen…") { changeLook() }.buttonStyle(.ds(.outline)).help("Font, size, colour and place of the verse and of the reference") }
            if !own {
                Field("Style") { ThemeMenu(model: model, choice: bible.bind(\.theme)).fixedSize() }
                Field("Text boxes") { BoxNames(first: bible.bind(\.firstBox), second: bible.second == nil ? nil : bible.bind(\.secondBox)) }.help("A theme styles boxes by these names")
            }
        }.padding(DS.Space.l).frame(width: 400).background(DS.panel).foregroundStyle(DS.ink).font(DS.body).preferredColorScheme(.dark)
    }
}
