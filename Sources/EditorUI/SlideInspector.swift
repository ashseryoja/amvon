import AppKit
import Core
import ProFormat
import Render
import SwiftUI

/// The slide itself: background, size, transition, notes, theme.
struct SlideInspector: View {
    @ObservedObject var editor: SlideEditor
    @State private var scales = true
    private static let sizes: [(ProSize, String)] = [(ProSize(1920, 1080), "HD"), (ProSize(3840, 2160), "4K"), (ProSize(1280, 720), "HD 720"), (ProSize(1920, 1200), "16 : 10"), (ProSize(1024, 768), "4 : 3"), (ProSize(1080, 1920), "Upright"), (ProSize(1080, 1080), "Square")]

    var body: some View {
        let s = editor.slide, doc = editor.host.document
        VStack(alignment: .leading, spacing: DS.Space.xl) {
            SwitchGroup("Background", s.drawsBackground) { on in editor.apply("Background") { $0.drawsBackground = on } } content: {
                HStack(spacing: DS.Space.s) { ColorDot("Background colour", s.background, alpha: false) { c in editor.apply("Background colour") { $0.background = c } }; Text("#\(s.background.hex)").font(DS.small).foregroundStyle(DS.ink3) }
            }
            if let doc, doc.content.cues.count > 1 {
                Button("Use on all slides") { editor.flush(); let on = s.drawsBackground, c = s.background; doc.step("Background of all slides") { SlideTools.eachSlide(&$0) { $0.drawsBackground = on; $0.background = c } } }.buttonStyle(.ds(.outline)).padding(.top, -DS.Space.m)
            }
            if let doc {
                Hairline()
                PropertyGroup("Transition") { TransitionFields(s.transition ?? doc.content.transition ?? .init(.cut, duration: 0), inherited: "Same as presentation", inherits: s.transition == nil) { t in editor.apply("Slide transition") { $0.transition = t } } }
                PropertyGroup("Theme") { ThemeButton(context: editor.context) { theme, all in editor.endTyping(); editor.flush(); Themes.apply(theme, to: doc, cues: all ? nil : editor.slideID.map { [$0] }) } }
                PropertyGroup("Notes") { NotesEditor(editor: editor).id(editor.slideID) }
            }
            Hairline()
            VStack(alignment: .leading, spacing: DS.Space.s) {
                let preset = Self.sizes.first { $0.0 == s.size }?.1
                MoreGroup(doc == nil ? "Slide size" : "Size of all slides", preset ?? "\(Int(s.size.width)) × \(Int(s.size.height))") {
                    VStack(alignment: .leading, spacing: DS.Space.m) {
                        Choice("Size presets", current: preset ?? "Own size") { ForEach(Self.sizes, id: \.1) { z in Button("\(z.1)   \(Int(z.0.width)) × \(Int(z.0.height))") { resize(z.0) } } }
                        HStack(spacing: DS.Space.s) {
                            NumberField("Slide width", s.size.width, caption: "W", in: 16...16384) { resize(ProSize($0, s.size.height)) }
                            NumberField("Slide height", s.size.height, caption: "H", in: 16...16384) { resize(ProSize(s.size.width, $0)) }
                        }
                        Toggle("Scale objects with it", isOn: $scales).toggleStyle(.ds)
                    }.padding(.bottom, DS.Space.l)
                }
                if let doc {
                    let own = doc.content.transition
                    MoreGroup("Default transition", own?.kind.title ?? "Same as output") { TransitionFields(own ?? .init(.cut, duration: 0), inherited: "Same as output", inherits: own == nil) { t in editor.flush(); doc.step("Presentation transition") { $0.transition = t } }.padding(.bottom, DS.Space.l) }
                }
            }
        }
    }
    private func resize(_ z: ProSize) {
        editor.endTyping(); editor.flush(); let k = scales
        if let doc = editor.host.document { doc.step("Slide size") { SlideTools.eachSlide(&$0) { SlideTools.resize(&$0, to: z, scaling: k) } } } else { editor.apply("Slide size") { SlideTools.resize(&$0, to: z, scaling: k) }; editor.commit() }
    }
}

/// Notes keep whatever styles they came with; new words follow their neighbours.
struct NotesEditor: View {
    @ObservedObject var editor: SlideEditor
    @State private var words: NSAttributedString?
    @State private var pause: Task<Void, Never>?
    static let look = RichText.attributes(font: "Helvetica Neue", size: 24, color: .white, alignment: .left)
    var body: some View {
        let stored = RichText.parse(editor.slide.notesRTF)
        PlainEditor(label: "Notes", text: words?.string ?? stored.string, size: 13, color: DS.ink, minLines: 4, changed: { t in
            words = (words ?? stored).retyped(as: t, empty: Self.look); pause?.cancel(); pause = Task { try? await Task.sleep(for: .milliseconds(700)); if !Task.isCancelled { save() } }
        }, focused: { if !$0 { save() } }, undo: { FlushingUndo { save() } }).padding(.horizontal, DS.Space.m).background(DS.well, in: .rect(cornerRadius: DS.Radius.s, style: .continuous))
            .overlay { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(DS.line).allowsHitTesting(false) }
            .onReceive(editor.leaving, perform: save).onDisappear(perform: save)
    }
    private func save() {
        pause?.cancel(); guard let t = words else { return }; words = nil
        if t.string != RichText.parse(editor.slide.notesRTF).string { editor.apply("Notes") { $0.notesRTF = t.length == 0 ? nil : t.rtfData }; editor.commit() }
    }
    static func write(_ t: String, to s: inout ProSlide) {
        let old = RichText.parse(s.notesRTF); guard old.string != t else { return }
        s.notesRTF = t.isEmpty ? nil : old.retyped(as: t, empty: look).rtfData
    }
}
