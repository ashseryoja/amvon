import QuickLookThumbnailing
import SwiftUI
import Core
import ProFormat
import Render

/// A choice that opens a menu.
struct DropMenu<Content: View>: View {
    let title: String, symbol: String?, content: Content
    init(_ title: String, symbol: String? = nil, @ViewBuilder content: () -> Content) { self.title = title; self.symbol = symbol; self.content = content() }
    var body: some View {
        Menu { content } label: {
            HStack(spacing: DS.Space.s) {
                if let symbol { Image(systemName: symbol).font(DS.caption) }
                Text(title).font(DS.small).lineLimit(1).truncationMode(.middle)
                Image(systemName: "chevron.down").font(DS.text(8, .medium)).foregroundStyle(DS.ink3)
            }.foregroundStyle(DS.ink2).padding(.horizontal, DS.Space.l).frame(height: DS.Height.control).background(DS.raised, in: .capsule).contentShape(.capsule)
        }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden)
    }
}
/// Rare actions of a panel.
struct MoreMenu<Content: View>: View {
    @ViewBuilder let content: Content
    var body: some View {
        Menu { content } label: { Image(systemName: "ellipsis").foregroundStyle(DS.ink2).frame(width: DS.Height.control, height: DS.Height.control).contentShape(.circle) }
            .menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize().help("More").accessibilityLabel("More")
    }
}
/// A small number with minus and plus.
struct Counter: View {
    let label: String, range: ClosedRange<Int>, step: Int, text: (Int) -> String
    @Binding var value: Int
    init(_ label: String, _ value: Binding<Int>, in range: ClosedRange<Int>, step: Int = 1, text: @escaping (Int) -> String = { "\($0)" }) { self.label = label; _value = value; self.range = range; self.step = step; self.text = text }
    private func move(_ by: Int) { value = min(range.upperBound, max(range.lowerBound, value + by * step)) }
    var body: some View {
        HStack(spacing: 0) {
            IconButton("minus", "Less", size: 28) { move(-1) }.disabled(value <= range.lowerBound)
            Text(text(value)).font(DS.small).monospacedDigit().lineLimit(1).frame(minWidth: 28)
            IconButton("plus", "More", size: 28) { move(1) }.disabled(value >= range.upperBound)
        }.background(DS.raised, in: .capsule).accessibilityElement().accessibilityLabel(label).accessibilityValue(text(value)).accessibilityAdjustableAction { move($0 == .increment ? 1 : -1) }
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
        DropMenu(model.title(choice) ?? "Plain", symbol: "paintpalette") {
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
    var body: some View { DropMenu(model.library, symbol: "books.vertical") { ForEach(model.libraries, id: \.self) { n in Button(n) { model.options.library = n } } }.help("Library for the new presentation") }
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
