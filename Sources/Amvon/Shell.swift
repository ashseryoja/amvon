import SwiftUI
import Core
import Render

/// Lays out whatever the modules registered. It knows nothing about any single feature.
/// Modules draw their content only: the shell gives each one its floating panel.
struct Shell: View {
    let context: AppContext
    @ObservedObject var ui: UIRegistry
    @AppStorage("sidebarWidth") private var sidebar = 248.0
    @AppStorage("toolsWidth") private var tools = 328.0
    @AppStorage("bottomHeight") private var bottom = 216.0
    @Environment(\.accessibilityReduceMotion) private var still
    init(_ c: AppContext) { context = c; ui = c.ui }
    /// With the library, the preview and the bins around.
    private var show: Bool { ui.mode == "show" || ui.mode == "browser" }

    var body: some View {
        VStack(spacing: 0) {
            bar
            HStack(spacing: 0) {
                if show, !ui.entries(.sidebar).isEmpty {
                    VStack(spacing: 8) { ForEach(ui.entries(.sidebar)) { $0.view().frame(maxWidth: .infinity, maxHeight: .infinity).dsPanel() } }.frame(width: sidebar)
                    ResizeGap($sidebar, in: 190...420)
                }
                VStack(spacing: 0) {
                    Group {
                        if let m = ui.entries(.mode).first(where: { $0.id == ui.mode }) { m.view().id(m.id) } else { EmptyState("square.dashed", "Nothing here yet", hint: "No module provides this view.") }
                    }.frame(maxWidth: .infinity, maxHeight: .infinity).dsPanel()
                    if show, !ui.entries(.bottom).isEmpty {
                        ResizeGap($bottom, in: 120...460, vertical: false, inverted: true)
                        HStack(spacing: 8) { ForEach(ui.entries(.bottom)) { $0.view().frame(maxWidth: .infinity, maxHeight: .infinity).dsPanel() } }.frame(height: bottom)
                    }
                }.frame(minWidth: 420)
                if show, !(ui.entries(.preview) + ui.entries(.transport) + ui.entries(.tool)).isEmpty {
                    ResizeGap($tools, in: 280...520, inverted: true)
                    VStack(spacing: 8) {
                        ForEach(ui.entries(.preview)) { $0.view().frame(maxWidth: .infinity).dsPanel() }
                        ForEach(ui.entries(.transport)) { $0.view().frame(maxWidth: .infinity).dsPanel() }
                        toolPanel
                    }.frame(width: tools)
                }
            }.padding([.horizontal, .bottom], 8)
        }.overlay { NoticeView(ui.notices) }.background(Ground()).ignoresSafeArea().tint(.white).foregroundStyle(DS.ink).font(DS.body).preferredColorScheme(.dark)
            .animation(still ? nil : DS.Motion.base, value: ui.mode)
            .background(SmallestSize(width: show ? sidebar + tools + 452 : 960, height: max(560, bottom + 300)))
    }
    private var bar: some View {
        MiddleLayout(gap: DS.Space.m) { left; HStack(spacing: DS.Space.m) { ForEach(ui.entries(.center)) { $0.view() } }; right }.padding(.trailing, DS.Space.l).frame(height: 48)
    }
    private var left: some View {
        let modes = ui.entries(.mode).filter { $0.order < 100 }
        return HStack(spacing: DS.Space.m) {
            Color.clear.frame(width: 68, height: 1) // window buttons
            if modes.count > 1 { Segments($ui.mode, modes.map { .init($0.id, $0.title, symbol: $0.symbol) }) }
            ForEach(ui.entries(.toolbar)) { $0.view() }
        }
    }
    private var right: some View {
        HStack(spacing: DS.Space.m) {
            let windows = ui.entries(.window), few = windows.filter { $0.order <= 50 }, rest = windows.filter { $0.order > 50 && $0.order < 200 }
            ForEach(few) { w in IconButton(w.symbol, w.title) { ui.openWindow(w.id) } }
            if !rest.isEmpty {
                Menu { ForEach(rest) { w in Button { ui.openWindow(w.id) } label: { Label(w.title, systemImage: w.symbol) } } } label: { Image(systemName: "ellipsis").foregroundStyle(DS.ink2).frame(width: DS.Height.control, height: DS.Height.control).contentShape(.circle) }
                    .menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize().help("More windows").accessibilityLabel("More windows")
            }
            IconButton("gearshape", "Settings") { ui.openWindow("settings") }
            Hairline(vertical: true).frame(height: 18)
            Air(title: "Audience", context.live, \.audienceEnabled); Air(title: "Stage", context.live, \.stageEnabled)
        }
    }
    @ViewBuilder private var toolPanel: some View {
        let all = ui.entries(.tool)
        if let current = all.first(where: { $0.id == ui.tool }) ?? all.first {
            VStack(spacing: 0) {
                HStack(spacing: 2) { ForEach(all) { t in IconButton(t.symbol, t.title, active: t.id == current.id) { ui.tool = t.id }; if t.id != all.last?.id { Spacer(minLength: 0) } } }.padding(DS.Space.s)
                Hairline()
                current.view().id(current.id).frame(maxWidth: .infinity, maxHeight: .infinity)
            }.dsPanel()
        } else { Spacer(minLength: 0) }
    }
}
/// Left, middle and right: the middle stands in the middle of the window as long as the sides leave room for it.
struct MiddleLayout: Layout {
    let gap: Double
    func sizeThatFits(proposal p: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        let all = subviews.map { $0.sizeThatFits(.unspecified) }
        return CGSize(width: p.width ?? all.reduce(0) { $0 + $1.width } + 2 * gap, height: p.height ?? all.map(\.height).max() ?? 0)
    }
    func placeSubviews(in b: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        guard subviews.count == 3 else { return }
        let middle = subviews[1].sizeThatFits(.unspecified).width, right = subviews[2].sizeThatFits(.unspecified).width, room = max(0, b.width - middle - right - 2 * gap), left = min(room, subviews[0].sizeThatFits(ProposedViewSize(width: room, height: b.height)).width)
        subviews[0].place(at: CGPoint(x: b.minX, y: b.midY), anchor: .leading, proposal: ProposedViewSize(width: left, height: b.height))
        subviews[1].place(at: CGPoint(x: min(max(b.midX - middle / 2, b.minX + left + gap), b.maxX - right - gap - middle), y: b.midY), anchor: .leading, proposal: .unspecified)
        subviews[2].place(at: CGPoint(x: b.maxX, y: b.midY), anchor: .trailing, proposal: ProposedViewSize(width: right, height: b.height))
    }
}
/// Keeps the window large enough for its panels.
private struct SmallestSize: NSViewRepresentable {
    let width: Double, height: Double
    final class Host: NSView {
        var size = CGSize.zero { didSet { if size != oldValue { apply() } } }
        override func viewDidMoveToWindow() { apply() }
        private func apply() {
            // Resizing the window from inside a layout pass is not allowed.
            DispatchQueue.main.async { [weak self] in
                guard let self, let w = self.window, w.contentMinSize != self.size else { return }
                w.contentMinSize = self.size
                let whole = w.contentView?.frame.size ?? self.size
                if whole.width < self.size.width || whole.height < self.size.height, !w.styleMask.contains(.fullScreen) { w.setContentSize(CGSize(width: max(whole.width, self.size.width), height: max(whole.height, self.size.height))) }
            }
        }
    }
    func makeNSView(context: Context) -> Host { let v = Host(); v.size = CGSize(width: width, height: height); return v }
    func updateNSView(_ v: Host, context: Context) { v.size = CGSize(width: width, height: height) }
}
/// Output switch. Red means people can see it.
struct Air: View {
    let title: String, live: LiveState, path: ReferenceWritableKeyPath<LiveState, Bool>
    @StateObject private var part: Part<Bool>
    init(title: String, _ live: LiveState, _ path: ReferenceWritableKeyPath<LiveState, Bool>) { self.title = title; self.live = live; self.path = path; _part = StateObject(wrappedValue: Part(live) { $0[keyPath: path] }) }
    var body: some View {
        let on = part.value
        Button { live[keyPath: path].toggle() } label: { HStack(spacing: 7) { Circle().fill(on ? .white : DS.ink4).frame(width: 7, height: 7); Text(title) } }
            .buttonStyle(.ds(on ? .live : .outline)).help(on ? "\(title) output is on. Click to turn it off." : "Turn \(title) output on").accessibilityValue(on ? "On" : "Off")
    }
}
struct SettingsRoot: View {
    let context: AppContext
    @ObservedObject private var ui: UIRegistry
    init(_ c: AppContext) { context = c; ui = c.ui }
    var body: some View {
        let all = ui.entries(.settings), current = all.first { $0.id == ui.settingsPage } ?? all.first
        HStack(spacing: 8) {
            VStack(alignment: .leading, spacing: 2) {
                Text("Settings").font(DS.display(17)).padding(.horizontal, DS.Space.m).padding(.bottom, DS.Space.m)
                ForEach(all) { e in Button { ui.settingsPage = e.id } label: { HStack(spacing: DS.Space.m) { Image(systemName: e.symbol).frame(width: 20).accessibilityHidden(true); Text(e.title).lineLimit(1) }.dsRow(selected: e.id == current?.id) }.buttonStyle(.plain) }
                Spacer()
            }.padding(DS.Space.m).frame(width: 210).dsPanel()
            Group {
                if let current { ScrollView { VStack(alignment: .leading, spacing: DS.Space.xl) { Text(current.title).font(DS.display(17)); current.view() }.padding(DS.Space.xxl).frame(maxWidth: 680, alignment: .leading).frame(maxWidth: .infinity) }.id(current.id) }
                else { EmptyState("gearshape", "No settings", hint: "Modules add their pages here.") }
            }.frame(maxWidth: .infinity, maxHeight: .infinity).dsPanel()
        }.padding(8).padding(.top, 28).overlay { NoticeView(context.ui.notices) }.background(Ground()).ignoresSafeArea().tint(.white).foregroundStyle(DS.ink).font(DS.body).toggleStyle(.ds).preferredColorScheme(.dark)
    }
}
/// Frame for windows opened by modules: black ground, title, content in one panel.
struct WindowRoot: View {
    let title: String, notices: Notices, content: AnyView
    var body: some View {
        VStack(spacing: 0) {
            Text(title).font(DS.display(13)).frame(maxWidth: .infinity).frame(height: 40)
            content.frame(maxWidth: .infinity, maxHeight: .infinity).dsPanel().padding([.horizontal, .bottom], 8)
        }.overlay { NoticeView(notices) }.background(Ground()).ignoresSafeArea().tint(.white).foregroundStyle(DS.ink).font(DS.body).preferredColorScheme(.dark)
    }
}
