import SwiftUI
import Core
import ProFormat
import Render

/// Layers down, screens across, from the front of the picture to its back. A white dot means the screen shows the layer.
struct LookMatrix: View {
    let context: AppContext, look: LookSpec, isLive: Bool, screens: [ScreenSpec], edit: (@escaping (inout LookSpec) -> Void) -> Void, editMasks: (UUID?) -> Void
    /// The room for the whole table; with many screens the columns get narrower before the table starts to scroll.
    let room: Double
    private var column: Double { min(176, max(120, (room - 150) / Double(max(screens.count, 1)) - DS.Space.l)) }
    var body: some View {
        Grid(alignment: .leading, horizontalSpacing: DS.Space.l, verticalSpacing: 0) {
            GridRow(alignment: .bottom) {
                Color.clear.frame(width: 150, height: 1)
                ForEach(screens) { s in
                    VStack(alignment: .leading, spacing: DS.Space.s) {
                        LookPreview(context: context, screenID: s.id, look: isLive ? nil : look).aspectRatio(s.size.width / max(s.size.height, 1), contentMode: .fit).clipShape(.rect(cornerRadius: DS.Radius.s, style: .continuous)).overlay { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(DS.line2) }
                        Text(s.name).font(DS.strong).lineLimit(1).help(s.name)
                    }.frame(width: column).padding(.bottom, DS.Space.m)
                }
            }
            line("Mask", "circle.dashed", height: 40) { s in MaskPicker(store: context.workspace.masks, mask: Binding(get: { look.screen(s.id).mask }, set: { m in change(s) { $0.mask = m } }), edit: editMasks).frame(width: column) }
            layer(.timers, "Timers", "timer"); layer(.props, "Props", "seal"); layer(.announcements, "Announcements", "megaphone")
            line("Presentation", "rectangle.on.rectangle", height: 40) { s in ThemePicker(context: context, theme: Binding(get: { look.screen(s.id).theme }, set: { t in change(s) { $0.theme = t } })).frame(width: column) }.help("The style of the words. Every song can take that of one theme slide; its file does not change.")
            layer(.slide, "Slide", "text.alignleft", isPart: true); layer(.media, "Media", "photo", isPart: true)
            layer(.videoInput, "Video input", "video")
        }
    }
    @ViewBuilder private func line<Cell: View>(_ name: String, _ symbol: String, height: Double, isPart: Bool = false, @ViewBuilder cell: @escaping (ScreenSpec) -> Cell) -> some View {
        if !isPart { Hairline().gridCellColumns(screens.count + 1) }
        GridRow {
            HStack(spacing: DS.Space.m) { Image(systemName: symbol).frame(width: 18); Text(name) }.font(isPart ? DS.small : DS.body).foregroundStyle(isPart ? DS.ink3 : DS.ink2).padding(.leading, isPart ? DS.Space.xxl : 0).frame(height: height)
            ForEach(screens) { s in cell(s) }
        }
    }
    private func layer(_ l: OutputLayer, _ name: String, _ symbol: String, isPart: Bool = false) -> some View { line(name, symbol, height: isPart ? 28 : 32, isPart: isPart) { s in cell(l, name, s, height: isPart ? 28 : 32) } }
    private func change(_ s: ScreenSpec, _ f: @escaping (inout LookSpec.Screen) -> Void) { edit { l in var x = l.screen(s.id); f(&x); l.screens[s.id] = x } }
    private func cell(_ l: OutputLayer, _ name: String, _ s: ScreenSpec, height: Double) -> some View {
        let on = look.screen(s.id).layers.contains(l)
        return Button { change(s) { if on { $0.layers.remove(l) } else { $0.layers.insert(l) } } } label: {
            ZStack { Circle().fill(on ? .white : .clear).overlay { Circle().strokeBorder(on ? .clear : DS.line3, lineWidth: 1) }; if on { Image(systemName: "checkmark").font(DS.caption.weight(.bold)).foregroundStyle(.black) } }
                .frame(width: 20, height: 20).frame(width: column, height: height, alignment: .leading).contentShape(.rect)
        }.buttonStyle(.plain).help("\(on ? "Hide" : "Show") \(name.lowercased()) on \(s.name)").accessibilityLabel("\(name) on \(s.name)").accessibilityValue(on ? "Shown" : "Hidden").accessibilityAddTraits(on ? .isSelected : [])
    }
}

/// A screen as another Look would show it.
private struct LookPreview: NSViewRepresentable {
    let context: AppContext, screenID: UUID, look: LookSpec?
    func makeNSView(context c: Context) -> OutputView { let v = OutputView(context: context, screenID: screenID); v.look = look; return v }
    func updateNSView(_ v: OutputView, context c: Context) { if v.screenID != screenID { v.screenID = screenID }; if v.look != look { v.look = look } }
}
