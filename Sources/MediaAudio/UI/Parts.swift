import SwiftUI
import UniformTypeIdentifiers
import Core
import Render
import ProFormat

@MainActor func clockText(_ s: Double?) -> String { s.map { LiveValues.duration(max(0, $0)) } ?? "–:––" }
/// Elapsed time rounds down while remaining time rounds up, so that together they never exceed the length.
@MainActor func elapsedText(_ s: Double) -> String { clockText(max(0, s + 0.001).rounded(.down)) }
extension MediaItem {
    /// How long it plays between its in and out points.
    func playingTime(of duration: Double) -> Double { max(0, min(outPoint ?? duration, duration) - inPoint) }
}

extension MediaScaling {
    var title: String { switch self { case .fit: "Fit"; case .fill: "Fill"; case .stretch: "Stretch"; case .fitWithBlur: "Fit, blurred edges" } }
}
extension PlaybackMode {
    var title: String { switch self { case .stop: "Stop at the end"; case .loop: "Loop"; case .next: "Play the next one" } }
    var symbol: String { switch self { case .stop: "arrow.right.to.line"; case .loop: "repeat"; case .next: "text.line.first.and.arrowtriangle.forward" } }
}
extension Core.Transition.Kind {
    var title: String { switch self { case .cut: "Cut"; case .dissolve: "Dissolve"; case .fadeThroughBlack: "Through black"; case .slideLeft: "Push left"; case .slideRight: "Push right"; case .slideUp: "Push up"; case .slideDown: "Push down"; case .zoom: "Zoom"; case .wipe: "Wipe" } }
}

/// A picker that looks like the rest: current value and a small arrow.
struct Choice<Value: Hashable>: View {
    let label: String; @Binding var value: Value; let items: [(Value, String)]
    init(_ label: String, _ value: Binding<Value>, _ items: [(Value, String)]) { self.label = label; _value = value; self.items = items }
    var body: some View {
        Menu {
            ForEach(items.indices, id: \.self) { i in Button { value = items[i].0 } label: { if items[i].0 == value { Label(items[i].1, systemImage: "checkmark") } else { Text(items[i].1) } } }
        } label: {
            HStack(spacing: 5) { Text(items.first { $0.0 == value }?.1 ?? "Choose").lineLimit(1); Image(systemName: "chevron.down").font(DS.caption).imageScale(.small).foregroundStyle(DS.ink3) }
                .font(DS.small).foregroundStyle(DS.ink).padding(.horizontal, 10).frame(minHeight: 28).background(DS.raised, in: .capsule).contentShape(.capsule)
        }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize().help(label).accessibilityLabel(label).accessibilityValue(items.first { $0.0 == value }?.1 ?? "")
    }
}
/// Slider with its value, which can also be typed. Double-click the name to go back to the default.
struct ValueSlider: View {
    let title: String; @Binding var value: Double; let range: ClosedRange<Double>; let neutral: Double; var suffix = ""; var scale = 1.0; var digits = 0
    var body: some View {
        HStack(spacing: DS.Space.m) {
            Text(title).font(DS.body).foregroundStyle(DS.ink2).lineLimit(1).frame(width: 104, alignment: .leading).contentShape(.rect).onTapGesture(count: 2) { value = neutral }.help("Double-click to reset")
            SlimSlider(title, value: $value, in: range)
            NumberField(title, value: Binding { value * scale } set: { value = min(range.upperBound, max(range.lowerBound, $0 / scale)) }, digits: digits, suffix: suffix)
        }.frame(minHeight: DS.Height.control)
    }
}
/// A short number with its unit; takes effect on Return or when leaving it.
struct NumberField: View {
    let title: String; @Binding var value: Double; var digits = 0; var suffix = ""; var width = 58.0
    @State private var text = ""
    @FocusState private var focused: Bool
    init(_ t: String, value: Binding<Double>, digits: Int = 0, suffix: String = "", width: Double = 58) { title = t; _value = value; self.digits = digits; self.suffix = suffix; self.width = width }
    private var shown: String { value.formatted(.number.precision(.fractionLength(0...digits)).grouping(.never)) + suffix }
    var body: some View {
        TextField("", text: $text).textFieldStyle(.plain).font(DS.small.monospacedDigit()).foregroundStyle(DS.ink).multilineTextAlignment(.trailing).focused($focused)
            .padding(.horizontal, 7).frame(width: width, height: 28).background(DS.well, in: .rect(cornerRadius: DS.Radius.s, style: .continuous)).overlay { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(focused ? DS.line3 : DS.line).allowsHitTesting(false) }
            .onAppear { text = shown }.onChange(of: value) { if !focused { text = shown } }.onSubmit(commit).onChange(of: focused) { if !focused { commit() } }.accessibilityLabel(title)
    }
    private func commit() {
        let t = text.replacingOccurrences(of: suffix, with: "").replacingOccurrences(of: ",", with: ".").trimmingCharacters(in: .whitespaces)
        if let v = Double(t), v.isFinite { value = v }
        text = shown
    }
}
/// A time that can be typed as seconds or as minutes and seconds.
struct TimeField: View {
    let title: String; @Binding var value: Double
    @State private var text = ""
    @FocusState private var focused: Bool
    static func format(_ s: Double) -> String { let t = max(0, s), m = Int(t) / 60; return String(format: "%d:%05.2f", m, t - Double(m * 60)) }
    static func parse(_ s: String) -> Double? {
        let p = s.replacingOccurrences(of: ",", with: ".").split(separator: ":").map { Double($0.trimmingCharacters(in: .whitespaces)) }
        guard (1...3).contains(p.count), p.allSatisfy({ $0 != nil && $0! >= 0 && $0!.isFinite }) else { return nil }
        return p.reduce(0) { $0 * 60 + $1! }
    }
    var body: some View {
        TextField("", text: $text).textFieldStyle(.plain).font(DS.small.monospacedDigit()).foregroundStyle(DS.ink).multilineTextAlignment(.center).focused($focused)
            .frame(width: 74, height: 28).background(DS.well, in: .rect(cornerRadius: DS.Radius.s, style: .continuous)).overlay { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(focused ? DS.line3 : DS.line).allowsHitTesting(false) }
            .onAppear { text = Self.format(value) }.onChange(of: value) { if !focused { text = Self.format(value) } }
            .onSubmit(commit).onChange(of: focused) { if !focused { commit() } }.accessibilityLabel(title).help(title)
    }
    private func commit() { if let v = Self.parse(text) { value = v }; text = Self.format(value) }
}

/// Position in a file with markers and in and out points. Dragging moves the picture along.
struct Scrubber: View {
    let label: String; let position: Double, duration: Double; var from = 0.0; var to: Double?; var markers: [MediaMarker] = []; var height = 22.0; var live = false; let seek: (Double) -> Void
    @State private var dragging: Double?
    var body: some View {
        GeometryReader { g in
            let w = max(1, g.size.width - 10), d = max(duration, 0.01), at = { (t: Double) in 5 + w * min(1, max(0, t / d)) }, end = to ?? d, p = dragging ?? position
            // The whole length reaches the rounded ends of the bar; the handle stops half its width before them.
            let left = from <= 0.01 ? 0 : at(from), right = end >= d - 0.01 ? g.size.width : at(end)
            ZStack(alignment: .leading) {
                Capsule().fill(DS.raised).frame(height: 4)
                Capsule().fill(DS.line2).frame(width: max(0, right - left), height: 4).offset(x: left)
                Capsule().fill(live ? DS.live : DS.ink).frame(width: max(0, at(p) - left), height: 4).offset(x: left)
                ForEach(markers) { m in Capsule().fill(DS.warn).frame(width: 2, height: 11).offset(x: at(m.time) - 1).help(m.name.isEmpty ? clockText(m.time) : m.name) }
                Circle().fill(DS.ink).frame(width: 10, height: 10).offset(x: at(p) - 5)
            }.frame(maxHeight: .infinity).contentShape(.rect)
                .gesture(DragGesture(minimumDistance: 0).onChanged { let t = min(d, max(0, ($0.location.x - 5) / w * d)); dragging = t; seek(t) }.onEnded { _ in DispatchQueue.main.asyncAfter(deadline: .now() + 0.15) { dragging = nil } })
        }.frame(height: height).accessibilityElement().accessibilityLabel(label).accessibilityValue(clockText(position)).accessibilityAdjustableAction { seek(position + ($0 == .increment ? 5 : -5)) }
    }
}

/// Thumbnail of a picture or video, or a symbol for anything else.
struct Thumbnail: View {
    let item: MediaItem; @ObservedObject var catalog: MediaCatalog
    @State private var image: CGImage?
    var body: some View {
        ZStack {
            DS.bg
            if let image {
                Image(decorative: image, scale: 1).resizable().aspectRatio(contentMode: item.scaling == .fill ? .fill : .fit).scaleEffect(x: item.settings.flipHorizontal ? -1 : 1, y: item.settings.flipVertical ? -1 : 1)
            } else { Image(systemName: item.kind == .audio ? "waveform" : item.kind == .input ? "video" : item.kind == .image ? "photo" : "film").font(DS.display(18)).foregroundStyle(DS.ink4) }
        }.clipped().task(id: Key(path: item.path, time: item.inPoint, state: catalog.info[item.path])) { image = await catalog.thumbnail(item) }
    }
    private struct Key: Equatable { let path: String, time: Double, state: MediaCatalog.Info? }
}
/// Shows a shared picture inside the interface, for example in the inspector.
struct SurfaceView: NSViewRepresentable {
    let feed: SurfaceFeed
    final class Host: NSView {
        var picture: MediaLayer?
        override func layout() { super.layout(); CATransaction.begin(); CATransaction.setDisableActions(true); picture?.frame = bounds; CATransaction.commit() }
    }
    func makeNSView(context: Context) -> Host { let v = Host(); v.wantsLayer = true; v.layer?.backgroundColor = .black; attach(v); return v }
    func updateNSView(_ v: Host, context: Context) { if context.coordinator.feed !== feed { attach(v) }; context.coordinator.feed = feed }
    func makeCoordinator() -> Box { Box(feed) }
    final class Box { var feed: SurfaceFeed; init(_ f: SurfaceFeed) { feed = f } }
    private func attach(_ v: Host) { v.picture?.removeFromSuperlayer(); let l = feed.makeLayer(); l.frame = v.bounds; v.layer?.addSublayer(l); v.picture = l }
}

/// Messages for the operator, with the next step when there is one.
struct NoticeBar: View {
    @ObservedObject var engine: MediaEngine
    var body: some View {
        if let n = engine.notice {
            HStack(alignment: .firstTextBaseline, spacing: DS.Space.m) {
                Image(systemName: n.isError ? "exclamationmark.triangle" : "checkmark.circle").foregroundStyle(n.isError ? DS.bad : DS.good)
                Text(n.text).font(DS.small).foregroundStyle(DS.ink2).fixedSize(horizontal: false, vertical: true).textSelection(.enabled)
                Spacer(minLength: 0)
                if let b = n.button { Button(b) { n.action?(); engine.notice = nil }.buttonStyle(.plain).font(DS.small).foregroundStyle(DS.ink).underline() }
                IconButton("xmark", "Dismiss", size: 28) { engine.notice = nil }
            }.padding(.horizontal, DS.Space.l).padding(.vertical, DS.Space.m)
        }
    }
}

/// Asks for a name in a small popover.
struct NamePrompt: View {
    let title: String; @State var name: String; var action = "Save"; let done: (String) -> Void
    @Environment(\.dismiss) private var dismiss
    private var clean: String { name.trimmingCharacters(in: .whitespacesAndNewlines) }
    private func finish() { guard !clean.isEmpty else { return }; done(clean); dismiss() }
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.l) {
            Text(title).font(DS.strong)
            TextField("Name", text: $name).dsField().frame(width: 220).onSubmit(finish)
            HStack { Spacer(); Button("Cancel") { dismiss() }.buttonStyle(.ds()); Button(action, action: finish).buttonStyle(.ds(.primary)).disabled(clean.isEmpty) }
        }.padding(DS.Space.xl).foregroundStyle(DS.ink)
    }
}

/// Drag between the bins, onto slides and into playlists. The type names are shared with other modules through `DragKind`.
enum MediaDrag {
    @MainActor static var dragged: Set<UUID> = []
    @MainActor static func provider(_ i: MediaItem, moving ids: Set<UUID>, file: URL?) -> NSItemProvider {
        dragged = ids.contains(i.id) ? ids : [i.id]
        let p = NSItemProvider()
        p.registerDataRepresentation(forTypeIdentifier: DragKind.mediaItem, visibility: .ownProcess) { done in done(try? JSONEncoder().encode(i), nil); return nil }
        if let file { p.registerObject(file as NSURL, visibility: .all) }
        p.suggestedName = i.name
        return p
    }
    static let types = [UTType(exportedAs: DragKind.mediaItem), UTType.fileURL]
    /// Files dropped from the Finder, in order.
    static func urls(_ providers: [NSItemProvider], _ done: @escaping @MainActor ([URL]) -> Void) {
        let g = DispatchGroup(), lock = NSLock()
        nonisolated(unsafe) var found: [Int: URL] = [:]
        for (i, p) in providers.enumerated() where p.canLoadObject(ofClass: URL.self) {
            g.enter(); _ = p.loadObject(ofClass: URL.self) { u, _ in if let u, u.isFileURL { lock.withLock { found[i] = u } }; g.leave() }
        }
        g.notify(queue: .main) { MainActor.assumeIsolated { done(found.sorted { $0.key < $1.key }.map(\.value)) } }
    }
}
