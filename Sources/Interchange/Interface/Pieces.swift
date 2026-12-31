import QuickLookThumbnailing
import SwiftUI
import Core
import ProFormat
import Render

/// A whole number. `zero`: what it is called when there is none; an empty field means the same.
struct CountField: View {
    let label: String, range: ClosedRange<Double>, step: Int, zero: String?, caption: String, width: CGFloat
    @Binding var value: Int
    init(_ label: String, _ value: Binding<Int>, in range: ClosedRange<Int>, step: Int = 1, zero: String? = nil, caption: String = "", width: CGFloat = 64) { self.label = label; _value = value; self.range = Double(range.lowerBound)...Double(range.upperBound); self.step = step; self.zero = zero; self.caption = caption; self.width = width }
    var body: some View {
        if let zero { NumberField(optional: label, value == 0 ? nil : Double(value), none: zero, caption: caption, in: range, step: Double(step), width: width) { value = Int($0 ?? 0) } }
        else { NumberField(label, Double(value), caption: caption, in: range, step: Double(step), width: width) { value = Int($0) } }
    }
}
/// The boxes texts go into, by the names a theme gives them. They count when typing ends.
struct BoxNames: View {
    @Binding var first: String
    let second: Binding<String>?
    var body: some View {
        HStack(spacing: DS.Space.s) {
            NameField("First box", first) { first = $0 }
            if let second { NameField("Second box", second.wrappedValue) { second.wrappedValue = $0 } }
        }.frame(width: 200)
    }
}
/// A row that can be ticked.
struct CheckRow: View {
    let title: String, detail: String, symbol: String?
    @Binding var isOn: Bool
    init(_ title: String, detail: String = "", symbol: String? = nil, isOn: Binding<Bool>) { self.title = title; self.detail = detail; self.symbol = symbol; _isOn = isOn }
    var body: some View {
        Button { isOn.toggle() } label: {
            HStack(spacing: DS.Space.m) {
                Image(systemName: isOn ? "checkmark.circle.fill" : "circle").foregroundStyle(isOn ? DS.ink : DS.ink4)
                if let symbol { Image(systemName: symbol).font(DS.small).foregroundStyle(DS.ink3).frame(width: 18) }
                Text(title).lineLimit(1); Spacer(minLength: DS.Space.m)
                Text(detail).font(DS.small).foregroundStyle(DS.ink3).monospacedDigit().lineLimit(1)
            }.dsRow()
        }.buttonStyle(.plain).accessibilityRepresentation { Toggle("\(title) \(detail)", isOn: $isOn) }
    }
}
struct ThemeMenu: View {
    @ObservedObject var model: InterchangeModel
    @Binding var choice: ThemeReference?
    var body: some View {
        Choice("Theme", current: model.title(choice) ?? "Plain", symbol: "paintpalette", look: .pill) {
            Button("Plain") { choice = nil }
            if !model.themes.isEmpty { Divider() }
            ForEach(model.themes) { t in
                if t.slides.count == 1 { Button(t.name) { choice = ThemeReference(theme: t.name, slideID: t.slides[0].id) } }
                else { Menu(t.name) { ForEach(t.slides, id: \.id) { s in Button(s.name) { choice = ThemeReference(theme: t.name, slideID: s.id) } } } }
            }
        }
    }
}
struct LibraryMenu: View {
    @ObservedObject var model: InterchangeModel
    var body: some View { Choice("Library for the new presentation", current: model.library, symbol: "books.vertical", look: .pill) { ForEach(model.libraries, id: \.self) { n in Button(n) { model.options.library = n } } } }
}
/// Buttons at the bottom of a page.
struct Footer<Content: View>: View {
    @ViewBuilder let content: Content
    var body: some View { VStack(spacing: 0) { Hairline(); HStack(spacing: DS.Space.m) { content }.padding(.horizontal, DS.Space.l).frame(height: 52) } }
}
/// Replaces a page while its task runs, and shows the report afterwards.
struct Working<Content: View>: View {
    @ObservedObject var job: Job
    let model: InterchangeModel
    @ViewBuilder let content: Content
    var body: some View {
        if let p = job.progress { ProgressPane(progress: p) { job.cancel() } } else if let r = job.report { ReportView(report: r, model: model) { job.report = nil } } else { content }
    }
}
struct ProgressPane: View {
    let progress: Progress, stop: () -> Void
    var body: some View {
        let p = progress
        return VStack(spacing: DS.Space.l) {
            Text(p.text).font(DS.title).lineLimit(1).truncationMode(.middle)
            ZStack(alignment: .leading) { Capsule().fill(DS.raised); if p.total > 0 { Capsule().fill(.white).frame(width: 280 * min(1, max(0.02, Double(p.done) / Double(p.total)))) } }.frame(width: 280, height: 4)
            Text(p.total > 0 ? "\(p.done.formatted()) of \(p.total.formatted())" : " ").font(DS.small).foregroundStyle(DS.ink3).monospacedDigit()
            Button("Stop", action: stop).buttonStyle(.ds(.outline)).keyboardShortcut(.cancelAction)
        }.padding(DS.Space.xxl).frame(maxWidth: .infinity, maxHeight: .infinity).accessibilityElement(children: .combine).accessibilityLabel(p.text)
    }
}
struct ReportView: View {
    let report: Report, model: InterchangeModel, close: () -> Void
    private func look(_ l: Report.Line.Level) -> (String, Color) { switch l { case .done: ("checkmark", DS.good); case .note: ("info", DS.ink3); case .skipped: ("arrow.turn.down.right", DS.warn); case .failed: ("xmark", DS.bad) } }
    var body: some View {
        VStack(spacing: 0) {
            PanelHeader(report.title, detail: report.cancelled ? "Stopped" : nil)
            ScrollView {
                LazyVStack(alignment: .leading, spacing: DS.Space.l) {
                    if report.lines.isEmpty { Text(report.cancelled ? "Stopped before anything was changed" : "Nothing to do").foregroundStyle(DS.ink3) }
                    ForEach(report.lines) { l in
                        HStack(alignment: .firstTextBaseline, spacing: DS.Space.l) {
                            Image(systemName: look(l.level).0).font(DS.caption.weight(.semibold)).foregroundStyle(look(l.level).1).frame(width: 16)
                            VStack(alignment: .leading, spacing: 3) { Text(l.text).foregroundStyle(DS.ink); if !l.detail.isEmpty { Text(l.detail).font(DS.small).foregroundStyle(DS.ink3) } }.textSelection(.enabled)
                        }.accessibilityElement(children: .combine)
                    }
                }.frame(maxWidth: 640, alignment: .leading).padding(DS.Space.xl).frame(maxWidth: .infinity, alignment: .leading)
            }
            Footer {
                IconButton("doc.on.doc", "Copy report") { NSPasteboard.general.clearContents(); NSPasteboard.general.setString(report.text, forType: .string) }
                if let u = report.location { IconButton("magnifyingglass", "Show in Finder") { NSWorkspace.shared.activateFileViewerSelecting([u]) } }
                Spacer()
                if let u = report.opens { Button("Open") { model.openInShow(u) }.buttonStyle(.ds(.outline)) }
                Button("Done", action: close).buttonStyle(.ds(.primary)).keyboardShortcut(.defaultAction)
            }
        }
    }
}
/// A picture of a file, from the system.
struct FilePicture: View {
    let url: URL?, symbol: String
    @State private var image: CGImage?
    var body: some View {
        ZStack { DS.well; if let image { Image(decorative: image, scale: 2).resizable().scaledToFill() } else { Image(systemName: symbol).font(DS.small).foregroundStyle(DS.ink4) } }
            .frame(width: 64, height: 36).clipShape(.rect(cornerRadius: DS.Radius.s / 2, style: .continuous))
            .task(id: url) {
                image = nil
                guard let url else { return }
                image = try? await QLThumbnailGenerator.shared.generateBestRepresentation(for: .init(fileAt: url, size: CGSize(width: 64, height: 36), scale: 2, representationTypes: .thumbnail)).cgImage
            }.accessibilityHidden(true)
    }
}
/// Slides about to be made.
struct SlideGrid<Caption: View>: View {
    let slides: [ExportSlide], minimum: Double, selected: Int?, live: Int?, tap: ((Int) -> Void)?
    @ViewBuilder let caption: (Int) -> Caption
    var body: some View {
        LazyVGrid(columns: [GridItem(.adaptive(minimum: minimum), spacing: DS.Space.l)], spacing: DS.Space.l) {
            ForEach(slides.indices, id: \.self) { i in
                VStack(spacing: 0) {
                    SlideThumbnail(slides[i].slide, width: minimum * 1.4)
                    HStack(spacing: DS.Space.s) { Text("\(i + 1)").monospacedDigit().foregroundStyle(DS.ink3); caption(i); Spacer(minLength: 0) }.font(DS.caption).lineLimit(1).padding(.horizontal, DS.Space.m).frame(height: 24)
                }.dsCard(selected: selected == i, live: live == i).contentShape(.rect).onTapGesture { tap?(i) }.id(i)
                    .accessibilityElement(children: .ignore).accessibilityLabel("Slide \(i + 1), \(slides[i].slide.elements.map(Plain.text).joined(separator: ", "))").accessibilityAddTraits(tap == nil ? [] : .isButton).accessibilityAction { tap?(i) }
            }
        }
    }
}
extension View {
    /// Accepts files dragged from Finder.
    func takesFiles(_ hovering: Binding<Bool>, _ take: @escaping @MainActor ([URL]) -> Void) -> some View { dropDestination(for: URL.self) { u, _ in take(u.filter(\.isFileURL)); return true } isTargeted: { hovering.wrappedValue = $0 } }
}
