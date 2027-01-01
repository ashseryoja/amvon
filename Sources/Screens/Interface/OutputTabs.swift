import AppKit
import SwiftUI
import Core
import ProFormat
import Render

enum OutputTab: String, CaseIterable { case hardware, colour, corners, alpha
    var title: String { switch self { case .hardware: "Hardware"; case .colour: "Colour"; case .corners: "Corners"; case .alpha: "Alpha key" } }
}
/// Settings in two columns, as wide as the window allows. What stands in them is alike in width, and gives way in a small window so that the names before it stay whole.
private struct Columns<Left: View, Right: View>: View {
    let left: Left, right: Right
    @State private var width = 420.0
    init(@ViewBuilder left: () -> Left, @ViewBuilder right: () -> Right) { self.left = left(); self.right = right() }
    var body: some View {
        HStack(alignment: .top, spacing: DS.Space.xxl) {
            VStack(alignment: .leading, spacing: DS.Space.s) { left }.frame(maxWidth: 420, alignment: .leading).onGeometryChange(for: Double.self) { $0.size.width } action: { width = $0 }
            VStack(alignment: .leading, spacing: DS.Space.s) { right }.frame(maxWidth: 420, alignment: .leading)
        }.frame(maxWidth: .infinity, alignment: .leading).environment(\.columnWidth, width)
    }
}
private struct ColumnWidth: EnvironmentKey { static let defaultValue = 420.0 }
private extension EnvironmentValues { var columnWidth: Double { get { self[ColumnWidth.self] } set { self[ColumnWidth.self] = newValue } } }
private struct InColumn: ViewModifier {
    let most: Double, rest: Double
    @Environment(\.columnWidth) private var column
    func body(content: Content) -> some View { content.frame(width: max(40, min(most, column - rest))) }
}
private extension View {
    /// `rest`: what the name and everything else in the line need.
    func inColumn(_ most: Double = 230, rest: Double = 100) -> some View { modifier(InColumn(most: most, rest: rest)) }
}

struct HardwareTab: View {
    let model: ScreensModel
    @ObservedObject var outputs: OutputController
    @ObservedObject var live: LiveState
    @Binding var screen: ScreenSpec
    @Binding var target: OutputTarget
    let index: Int
    private var isOwn: Bool { model.wantsOwnFormat == screen.id || SignalFormat.of(screen.outputSize, target.ndi ?? NDISignal()) == nil }
    private var signal: Binding<NDISignal> { Binding(get: { target.ndi ?? NDISignal() }, set: { target.ndi = $0 }) }

    var body: some View {
        Columns {
            Field("Output") { Choice("Output", current: target.title(in: outputs.displays)) { choices }.inColumn() }
            if case .ndi(let name) = target.kind {
                Field("Name") { NameField("Signal name", name) { target.kind = .ndi(name: $0) }.id(index).inColumn() }
                Field("Format") { Choice("Format", current: isOwn ? "Own size" : SignalFormat.of(screen.outputSize, signal.wrappedValue)?.title) {
                    ForEach(SignalFormat.all) { f in Tick(f.title, !isOwn && f == SignalFormat.of(screen.outputSize, signal.wrappedValue)) { model.wantsOwnFormat = nil; screen.send(index, to: .ndi(f, name: name)) } }
                    Divider(); Tick("Own size", isOwn) { model.wantsOwnFormat = screen.id }
                }.inColumn() }
                if isOwn {
                    size
                    Field("Frame rate") { Choice("Frames per second", current: SignalFormat.rate(signal.wrappedValue)) { ForEach(SignalFormat.rates, id: \.title) { r in Tick(r.title, signal.wrappedValue.rateN == r.n && signal.wrappedValue.rateD == r.d) { signal.wrappedValue.rateN = r.n; signal.wrappedValue.rateD = r.d } } }.frame(width: 110) }
                }
            } else { size }
            Field("Delay") { HStack(spacing: DS.Space.s) { NumberField("Delay in frames", Binding(get: { Double(target.delayFrames) }, set: { target.delayFrames = Int($0) }), in: 0...60, width: 62); Text("frames").foregroundStyle(DS.ink3) } }
        } right: {
            switch target.kind {
            case .display: part
            case .ndi:
                Field("Send sound") { Switch("Send sound", signal.sendsSound) }.help("Everything Amvon plays goes along with the picture: media, audio, DJ and video inputs")
                Field("Groups") { NameField("Groups", signal.wrappedValue.groups, prompt: "Everyone", allowsEmpty: true, width: 180) { signal.wrappedValue.groups = $0 }.id(index) }.help("Only receivers in one of these groups see the signal. Separate several with commas.")
                SignalStatus(signals: outputs.signals, key: .init(screen: screen.id, output: index), isOn: screen.isStage ? live.stageEnabled : live.audienceEnabled, switchName: screen.isStage ? "Stage" : "Audience")
            default: EmptyView()
            }
        }
    }
    @ViewBuilder private var choices: some View {
        Section("Displays") { ForEach(Array(outputs.displays.enumerated()), id: \.element.id) { n, d in Tick("\(n + 1). \(d.name), \(d.summary)", target.display(in: outputs.displays)?.id == d.id) { screen.send(index, to: .display(d)) } } }
        if case .display(_, let n) = target.kind, target.display(in: outputs.displays) == nil { Section("Not connected") { Tick(n, true) {} } }
        Section("Network") { Menu("NDI signal") { ForEach(SignalFormat.all) { f in Tick(f.title, target.isNDI && f == SignalFormat.of(screen.outputSize, signal.wrappedValue)) { model.wantsOwnFormat = nil; screen.send(index, to: .ndi(f, name: name)) } } } }
        Section("On this Mac") { Tick("Window", target.kind == .window) { screen.send(index, to: .window) }; Tick("No output", target.kind == .none) { screen.send(index, to: .nowhere) } }
    }
    private var name: String { if case .ndi(let n) = target.kind { n } else { model.freeSignalName() } }
    private static let sizes: [(String, Double, Double)] = [("Full HD, 1920 × 1080", 1920, 1080), ("4K, 3840 × 2160", 3840, 2160), ("HD, 1280 × 720", 1280, 720), ("1920 × 1200", 1920, 1200), ("4:3, 1024 × 768", 1024, 768), ("Upright, 1080 × 1920", 1080, 1920), ("Square, 1080 × 1080", 1080, 1080)]
    private var size: some View {
        let one = screen.outputSize
        return Field("Size") {
            HStack(spacing: DS.Space.s) {
                NumberField("Width", Binding(get: { one.width.rounded() }, set: { screen.fill(ProSize($0, one.height)) }), in: 16...8192, width: 70); Times(); NumberField("Height", Binding(get: { one.height.rounded() }, set: { screen.fill(ProSize(one.width, $0)) }), in: 16...8192, width: 70)
                IconMenu("chevron.down", "Common sizes") {
                    ForEach(outputs.displays) { d in Tick("\(d.name), \(ProSize(d.pixels.width, d.pixels.height).text)", one == ProSize(d.pixels.width, d.pixels.height)) { screen.fill(ProSize(d.pixels.width, d.pixels.height)) } }
                    Divider(); ForEach(Self.sizes, id: \.0) { s in Tick(s.0, one == ProSize(s.1, s.2)) { screen.fill(ProSize(s.1, s.2)) } }
                }
            }
        }
    }
    @ViewBuilder private var part: some View {
        let now = DisplayPart.of(target.frame), p = model.wantsOwnPart == screen.id ? .own : now.part
        Field("Fills") { Choice("Part of the display", current: p.title) { ForEach(DisplayPart.allCases, id: \.self) { x in Tick(x.title, x == p) { model.wantsOwnPart = x == .own ? screen.id : nil; if x != .own { place(x.cell(0)) } } } }.frame(width: 150) }
        if p == .own { Field("Left, top, width, height, %") { HStack(spacing: DS.Space.xs) { percent("Left", \.x); percent("Top", \.y); percent("Width", \.width, 2); percent("Height", \.height, 2) } } }
        else if p != .full {
            let g = p.grid
            HStack { Spacer(); Grid(horizontalSpacing: 2, verticalSpacing: 2) { ForEach(0..<g.rows, id: \.self) { r in GridRow { ForEach(0..<g.columns, id: \.self) { c in cell(r * g.columns + c, r * g.columns + c == now.cell) { place(p.cell(r * g.columns + c)) } } } } }.frame(width: 150, height: 84) }
        }
    }
    private func place(_ f: ProRect) { target.frame = f; if let d = target.display(in: outputs.displays) { screen.fit(index, to: d) } }
    private func cell(_ n: Int, _ on: Bool, _ choose: @escaping () -> Void) -> some View {
        Button(action: choose) { ZStack { RoundedRectangle(cornerRadius: DS.Radius.s / 2, style: .continuous).fill(on ? .white : DS.raised); Text("\(n + 1)").font(DS.small).foregroundStyle(on ? .black : DS.ink3) }.contentShape(.rect) }.buttonStyle(.plain).accessibilityLabel("Part \(n + 1)").accessibilityAddTraits(on ? .isSelected : [])
    }
    private func percent(_ n: String, _ k: WritableKeyPath<ProRect, Double>, _ least: Double = 0) -> some View { NumberField(n, Binding(get: { (target.frame[keyPath: k] * 1000).rounded() / 10 }, set: { var f = target.frame; f[keyPath: k] = $0 / 100; place(f) }), in: least...100, digits: 1, width: 42) }
}

/// Whether others can see the signal, and how many do.
private struct SignalStatus: View {
    @ObservedObject var signals: SignalStates
    let key: OutputPlan.Key, isOn: Bool, switchName: String
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.s) {
            Text(text).font(DS.small).foregroundStyle(DS.ink3).fixedSize(horizontal: false, vertical: true)
            HStack(alignment: .firstTextBaseline, spacing: DS.Space.xs) { Text(NDILibrary.notice); Link("ndi.video", destination: URL(string: "https://ndi.video/")!).foregroundStyle(DS.ink3) }.font(DS.caption).foregroundStyle(DS.ink4)
        }.padding(.top, DS.Space.s)
    }
    private var text: String {
        guard isOn, let s = signals.all[key] else { return "Others in the network see it while \(switchName) is on." }
        switch s.state {
        case .starting: return "Starting…"
        case .failed: return "The signal could not start. Another program may already send one of this name."
        case .sending(let n): return "In the network as “\(s.name ?? "")”. " + (n == 0 ? "Nobody receives it yet." : "Received by \(n).")
        }
    }
}

struct ColourTab: View {
    @Binding var target: OutputTarget
    private var isPlain: Bool { target.red == 0 && target.green == 0 && target.blue == 0 && target.gamma == 0 && target.black == 0 }
    var body: some View {
        Columns { level("Red", $target.red); level("Green", $target.green); level("Blue", $target.blue) } right: {
            level("Midtones", $target.gamma); level("Black level", $target.black, 0...1)
            HStack { Spacer(); Button("Reset") { var t = target; t.red = 0; t.green = 0; t.blue = 0; t.gamma = 0; t.black = 0; target = t }.buttonStyle(.ds(.outline)).disabled(isPlain).help("Colours as they are on the slides") }
        }
    }
    private func level(_ n: String, _ v: Binding<Double>, _ r: ClosedRange<Double> = -1...1) -> some View {
        Field(n) { HStack(spacing: DS.Space.m) { SlimSlider(n, value: v, in: r).inColumn(150, rest: 190); NumberField(n + " in percent", Binding(get: { (v.wrappedValue * 100).rounded() }, set: { v.wrappedValue = $0 / 100 }), in: r.lowerBound * 100...r.upperBound * 100, width: 62) } }
    }
}

struct CornersTab: View {
    @Binding var target: OutputTarget
    let size: ProSize
    static let names = ["Top left", "Top right", "Bottom right", "Bottom left"]
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.m) {
            HStack(spacing: DS.Space.l) {
                Switch("Move the corners", $target.cornersEnabled); Text("Move the corners").font(DS.body)
                Text("Drag them in the picture or type pixels inwards.").font(DS.small).foregroundStyle(DS.ink3).lineLimit(1).opacity(target.cornersEnabled ? 1 : 0)
                Spacer(minLength: 0); Button("Reset") { target.corners = CornerMath.straight }.buttonStyle(.ds(.outline)).disabled(target.corners.allSatisfy { $0 == ProSize(0, 0) })
            }
            if target.cornersEnabled { Grid(alignment: .leading, horizontalSpacing: DS.Space.xxl * 2, verticalSpacing: DS.Space.l) { GridRow { corner(0); corner(1) }; GridRow { corner(3); corner(2) } } }
        }
    }
    private func corner(_ n: Int) -> some View {
        VStack(alignment: .leading, spacing: DS.Space.s) { SectionLabel(Self.names[n]); HStack(spacing: DS.Space.l) { one(n, "X", "across", \.width, size.width, CornerMath.isRight(n)); one(n, "Y", "down", \.height, size.height, CornerMath.isLow(n)) } }.fixedSize()
    }
    private func one(_ n: Int, _ axis: String, _ word: String, _ k: WritableKeyPath<ProSize, Double>, _ length: Double, _ isFar: Bool) -> some View {
        // Kept as a part of the length, measured to the right and down.
        HStack(spacing: DS.Space.s) { Text(axis).font(DS.body).foregroundStyle(DS.ink3); NumberField("\(Self.names[n]), \(word)", Binding(get: { target.corners.indices.contains(n) ? (abs(target.corners[n][keyPath: k]) * length).rounded() : 0 }, set: { v in
            var c = target.corners.count == 4 ? target.corners : CornerMath.straight; c[n][keyPath: k] = v / max(length, 1) * (isFar ? -1 : 1); target.corners = c
        }), in: 0...(length * 0.45).rounded(), width: 64) }
    }
}

struct AlphaTab: View {
    @Binding var target: OutputTarget
    private enum Kind: Hashable { case none, straight, premultiplied, key }
    private var kind: Binding<Kind> { Binding(get: {
        if target.alphaKey { return .key }
        guard target.isNDI else { return .none }
        switch target.ndi?.alpha ?? .none { case .none: return .none; case .straight: return .straight; case .premultiplied: return .premultiplied }
    }, set: { k in
        var t = target; t.alphaKey = k == .key
        if t.isNDI { var s = t.ndi ?? NDISignal(); s.alpha = k == .straight ? .straight : k == .premultiplied ? .premultiplied : .none; t.ndi = s }
        target = t
    }) }
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.m) {
            Segments(kind, (target.isNDI ? [.init(.none, "None"), .init(.straight, "Straight"), .init(.premultiplied, "Premultiplied"), .init(.key, "Key only")] : [.init(.none, "None"), .init(.key, "Key only")])).fixedSize()
            Text(hint).font(DS.small).foregroundStyle(DS.ink3)
        }.frame(maxWidth: .infinity, alignment: .leading)
    }
    private var hint: String {
        switch kind.wrappedValue {
        case .none: "The whole picture with its background."
        case .straight: "Without a background, for laying words over video. The usual choice for vMix, OBS and Resolume."
        case .premultiplied: "Without a background, with colours already multiplied by the transparency."
        case .key: "White where there is a picture and black where there is none, for a keyer."
        }
    }
}
