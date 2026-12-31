import AppKit
import Combine
import Core
import Render
import SwiftUI

/// The icon in the menu bar of the Mac. A click opens a small window with whatever the modules put into the slot `menuBar`:
/// what is on the screen and what plays, to be steered while another program is in front.
@MainActor final class MenuBar: NSObject {
    private let context: AppContext
    private var item: NSStatusItem?, panel: DropPanel?, watchers: [Any] = [], bag: Set<AnyCancellable> = []
    private let busy: Part<Bool>
    init(_ c: AppContext) {
        context = c; busy = Part(c.live) { l in OutputLayer.allCases.contains(where: l.isActive) }
        super.init()
        UserDefaults.standard.register(defaults: [UIRegistry.menuBarKey: true])
        NotificationCenter.default.publisher(for: UserDefaults.didChangeNotification).receive(on: DispatchQueue.main).sink { [weak self] _ in self?.follow() }.store(in: &bag)
        busy.$value.receive(on: DispatchQueue.main).sink { [weak self] _ in self?.draw() }.store(in: &bag)
        follow()
    }
    /// Shows the icon or takes it away, as the settings say.
    private func follow() {
        let wanted = UserDefaults.standard.bool(forKey: UIRegistry.menuBarKey)
        if wanted, item == nil {
            // A new icon would stand furthest left, where the camera or a program that tidies the menu bar hides it. ⌘ moves it.
            let position = "NSStatusItem Preferred Position Amvon"; if UserDefaults.standard.object(forKey: position) == nil { UserDefaults.standard.set(300.0, forKey: position) }
            let i = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength); i.autosaveName = "Amvon"; i.behavior = .removalAllowed; i.isVisible = true
            i.button?.target = self; i.button?.action = #selector(toggle); i.button?.sendAction(on: [.leftMouseDown, .rightMouseDown]); i.button?.setAccessibilityLabel("Amvon"); i.button?.toolTip = "Amvon: the screen and the music"
            item = i; draw()
            // Dragged out of the menu bar with ⌘: the settings hear of it.
            i.publisher(for: \.isVisible).dropFirst().filter { !$0 }.receive(on: DispatchQueue.main).sink { _ in UserDefaults.standard.set(false, forKey: UIRegistry.menuBarKey) }.store(in: &bag)
        } else if !wanted, let i = item { close(); item = nil; NSStatusBar.system.removeStatusItem(i) }
    }
    private func draw() {
        let c = NSImage.SymbolConfiguration(pointSize: 14, weight: .regular)
        item?.button?.image = NSImage(systemSymbolName: busy.value ? "play.rectangle.fill" : "play.rectangle", accessibilityDescription: busy.value ? "Amvon, something is on" : "Amvon")?.withSymbolConfiguration(c)
    }

    @objc private func toggle() { panel == nil ? open() : close() }
    func open() {
        guard panel == nil else { return }
        let p = DropPanel(); panel = p; p.onCancel = { [weak self] in self?.close() }
        p.contentView = NSHostingView(rootView: MenuBarRoot(ui: context.ui, close: { [weak self] in self?.close() }) { [weak self] s in DispatchQueue.main.async { self?.place(s) } }) // not from inside its own layout
        (p.contentView as? NSHostingView<MenuBarRoot>)?.sizingOptions = []
        place(CGSize(width: MenuBarRoot.width, height: 420)); p.contentView?.layoutSubtreeIfNeeded(); p.makeKeyAndOrderFront(nil)
        item?.button?.highlight(true)
        // A click anywhere else closes it, in Amvon or in another program.
        watchers = [NSEvent.addLocalMonitorForEvents(matching: [.leftMouseDown, .rightMouseDown]) { [weak self] e in
            MainActor.assumeIsolated { if let self, let p = self.panel, e.window !== p, e.window !== self.item?.button?.window, !(p.childWindows ?? []).contains(where: { $0 === e.window }) { self.close() } }; return e
        }, NSEvent.addGlobalMonitorForEvents(matching: [.leftMouseDown, .rightMouseDown]) { [weak self] _ in MainActor.assumeIsolated { self?.close() } }].compactMap { $0 }
    }
    func close() {
        watchers.forEach(NSEvent.removeMonitor); watchers = []
        item?.button?.highlight(false)
        // Its picture of the screen costs nothing while it is closed.
        panel?.contentView = nil; panel?.orderOut(nil); panel = nil
    }
    /// Opens it and hands the window over, for `--window menubar --snapshot`.
    func sample() -> NSWindow? { open(); return panel }
    private var screen: NSScreen? { item?.button?.window?.screen ?? .main }
    private var room: CGRect { (screen?.visibleFrame ?? CGRect(x: 0, y: 0, width: 1200, height: 800)).insetBy(dx: 8, dy: 6) }
    private func place(_ size: CGSize) {
        let icon = item?.button?.window?.frame ?? CGRect(x: room.midX, y: room.maxY, width: 0, height: 0)
        panel?.setFrame(Self.frame(size, under: icon, in: room), display: true)
    }
    /// Hangs in the middle under the icon and stays on the screen.
    static func frame(_ s: CGSize, under icon: CGRect, in room: CGRect) -> CGRect {
        let h = min(s.height, room.height)
        return CGRect(x: max(room.minX, min(icon.midX - s.width / 2, room.maxX - s.width)).rounded(), y: (room.maxY - h).rounded(), width: s.width, height: h.rounded(.up))
    }
}

/// A window without a frame that takes keys and clicks without bringing Amvon to the front.
private final class DropPanel: NSPanel {
    var onCancel: () -> Void = {}
    init() {
        super.init(contentRect: .zero, styleMask: [.borderless, .nonactivatingPanel], backing: .buffered, defer: false)
        level = .popUpMenu; collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary, .transient, .ignoresCycle]; appearance = NSAppearance(named: .darkAqua)
        isOpaque = false; backgroundColor = .clear; hasShadow = true; hidesOnDeactivate = false; isReleasedWhenClosed = false; animationBehavior = .utilityWindow
    }
    override var canBecomeKey: Bool { true }
    override func cancelOperation(_ sender: Any?) { onCancel() }
}

struct MenuBarRoot: View {
    static let width = 344.0
    @ObservedObject var ui: UIRegistry
    let close: () -> Void, sized: (CGSize) -> Void
    var body: some View {
        ScrollView {
            VStack(spacing: 0) {
                HStack(spacing: DS.Space.s) {
                    Text("Amvon").font(DS.display(13)); Spacer(minLength: 0)
                    IconButton("macwindow", "Open Amvon", size: 28) { close(); NSApp.activate(); ui.openWindow("main") }
                }.padding(.leading, DS.Space.l).padding(.trailing, DS.Space.m).frame(height: 40)
                ForEach(ui.entries(.menuBar)) { Hairline(); $0.view() }
            }.frame(width: Self.width).onGeometryChange(for: CGSize.self) { $0.size } action: { sized($0) }
        }.scrollBounceBehavior(.basedOnSize).scrollIndicators(.never)
            .background(Ground()).clipShape(.rect(cornerRadius: DS.Radius.l, style: .continuous)).overlay { RoundedRectangle(cornerRadius: DS.Radius.l, style: .continuous).strokeBorder(DS.line2).allowsHitTesting(false) }
            .ignoresSafeArea().tint(.white).foregroundStyle(DS.ink).font(DS.body).preferredColorScheme(.dark)
    }
}
