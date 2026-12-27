import AppKit
import SwiftUI
import Combine
import Core
import Render
#if canImport(ShowUI)
import ShowUI
#endif
#if canImport(EditorUI)
import EditorUI
#endif
#if canImport(Screens)
import Screens
#endif
#if canImport(MediaAudio)
import MediaAudio
#endif
#if canImport(LiveTools)
import LiveTools
#endif
#if canImport(Automation)
import Automation
#endif
#if canImport(Interchange)
import Interchange
#endif

// Options for development and tests:
//   AMVON_WORKSPACE=<folder>   use another workspace instead of the user's
//   --mode <id>                start in this mode;  --window <id>  also open this window ("settings" for settings)
//   --gallery                  sample content instead of the modules: the design reference
//   --snapshot <file.png>      draw the front window to a picture and quit; nothing appears on outputs
let arguments = CommandLine.arguments
func option(_ n: String) -> String? { arguments.firstIndex(of: n).flatMap { arguments.indices.contains($0 + 1) ? arguments[$0 + 1] : nil } }

@MainActor final class AppDelegate: NSObject, NSApplicationDelegate {
    let context = AppContext(workspace: ProcessInfo.processInfo.environment["AMVON_WORKSPACE"].map { Workspace(root: URL(fileURLWithPath: $0)) } ?? Workspace())
    let modules: [any FeatureModule] = {
        var m: [any FeatureModule] = []
        #if canImport(ShowUI)
        m.append(ShowUIModule())
        #endif
        #if canImport(EditorUI)
        m.append(EditorUIModule())
        #endif
        #if canImport(Screens)
        m.append(ScreensModule())
        #endif
        #if canImport(MediaAudio)
        m.append(MediaAudioModule())
        #endif
        #if canImport(LiveTools)
        m.append(LiveToolsModule())
        #endif
        #if canImport(Automation)
        m.append(AutomationModule())
        #endif
        #if canImport(Interchange)
        m.append(InterchangeModule())
        #endif
        return m
    }()
    var windows: [String: NSWindow] = [:]
    var bag: Set<AnyCancellable> = []

    func applicationDidFinishLaunching(_ n: Notification) {
        context.ui.openWindow = { [weak self] in self?.open($0) }
        if arguments.contains("--gallery") { Gallery.install(context.ui) } else { modules.forEach { $0.activate(context) } }
        if let m = option("--mode") { context.ui.mode = m }
        let w = make("main", "Amvon", CGSize(width: 1440, height: 860), Shell(context))
        w.setFrameAutosaveName(option("--snapshot") == nil ? "Main" : "")
        w.makeKeyAndOrderFront(nil)
        context.ui.$menuItems.receive(on: DispatchQueue.main).sink { [weak self] _ in self?.buildMenu() }.store(in: &bag)
        if let id = option("--window") { open(id) }
        if let path = option("--snapshot") { DispatchQueue.main.asyncAfter(deadline: .now() + 2) { self.snapshot(path) } } else { NSApp.activate() }
    }
    func applicationShouldTerminateAfterLastWindowClosed(_ s: NSApplication) -> Bool { false }
    func applicationShouldHandleReopen(_ s: NSApplication, hasVisibleWindows: Bool) -> Bool { windows["main"]?.makeKeyAndOrderFront(nil); return true }
    func applicationWillTerminate(_ n: Notification) {
        context.documents.saveAll()
        let ws = context.workspace
        ws.playlists.save(); ws.media.save(); ws.timers.save(); ws.messages.save(); ws.props.save(); ws.macros.save(); ws.clearGroups.save(); ws.screens.save(); ws.looks.save(); ws.masks.save(); ws.stageLayouts.save(); ws.groupColors.save(); ws.slideLabels.save(); ws.externalLibraries.save()
    }
    func make<V: View>(_ id: String, _ title: String, _ size: CGSize, _ view: V) -> NSWindow {
        let w = NSWindow(contentRect: CGRect(origin: .zero, size: size), styleMask: [.titled, .closable, .miniaturizable, .resizable, .fullSizeContentView], backing: .buffered, defer: false)
        w.title = title; w.titlebarAppearsTransparent = true; w.titleVisibility = .hidden; w.backgroundColor = .black; w.isMovableByWindowBackground = false; w.isReleasedWhenClosed = false; w.appearance = NSAppearance(named: .darkAqua); w.contentView = NSHostingView(rootView: view); w.setContentSize(size); w.center()
        windows[id] = w
        return w
    }
    func open(_ id: String) {
        if let w = windows[id] { w.makeKeyAndOrderFront(nil); return }
        if id == "settings" { make(id, "Settings", CGSize(width: 860, height: 600), SettingsRoot(context: context)).makeKeyAndOrderFront(nil); return }
        guard let e = context.ui.entries(.window).first(where: { $0.id == id }) else { return }
        make(id, e.title, CGSize(width: 1000, height: 680), WindowRoot(title: e.title, content: e.view())).makeKeyAndOrderFront(nil)
    }
    func snapshot(_ path: String) {
        let w = option("--window").flatMap { windows[$0] } ?? windows["main"]!
        w.displayIfNeeded()
        if let v = w.contentView, let rep = v.bitmapImageRepForCachingDisplay(in: v.bounds) { v.cacheDisplay(in: v.bounds, to: rep); try? rep.representation(using: .png, properties: [:])?.write(to: URL(fileURLWithPath: path)) }
        NSApp.terminate(nil)
    }

    // MARK: Menu
    final class ActionItem: NSMenuItem {
        private let run: () -> Void
        init(_ title: String, _ key: String, _ mods: NSEvent.ModifierFlags, _ run: @escaping () -> Void) { self.run = run; super.init(title: title, action: #selector(fire), keyEquivalent: key); keyEquivalentModifierMask = mods; target = self }
        required init(coder: NSCoder) { fatalError("not used") }
        @objc func fire() { run() }
    }
    func buildMenu() {
        let bar = NSMenu()
        func menu(_ t: String) -> NSMenu { let i = NSMenuItem(), m = NSMenu(title: t); i.submenu = m; bar.addItem(i); return m }
        let app = menu("Amvon")
        app.addItem(withTitle: "About Amvon", action: #selector(NSApplication.orderFrontStandardAboutPanel(_:)), keyEquivalent: ""); app.addItem(.separator())
        app.addItem(ActionItem("Settings…", ",", .command) { [weak self] in self?.open("settings") }); app.addItem(.separator())
        app.addItem(withTitle: "Hide Amvon", action: #selector(NSApplication.hide(_:)), keyEquivalent: "h"); app.addItem(withTitle: "Quit Amvon", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
        var custom = Dictionary(grouping: context.ui.menuItems, by: \.menu)
        func fill(_ m: NSMenu) { custom.removeValue(forKey: m.title)?.forEach { m.addItem(ActionItem($0.title, $0.key, $0.modifiers, $0.action)) } }
        fill(menu("File"))
        let edit = menu("Edit")
        edit.addItem(ActionItem("Undo", "z", .command) { [weak self] in self?.undo(#selector(UndoManager.undo)) }); edit.addItem(ActionItem("Redo", "z", [.command, .shift]) { [weak self] in self?.undo(#selector(UndoManager.redo)) }); edit.addItem(.separator())
        for (t, a, k) in [("Cut", #selector(NSText.cut(_:)), "x"), ("Copy", #selector(NSText.copy(_:)), "c"), ("Paste", #selector(NSText.paste(_:)), "v"), ("Select All", #selector(NSText.selectAll(_:)), "a")] { edit.addItem(withTitle: t, action: a, keyEquivalent: k) }
        fill(edit)
        for t in custom.keys.filter({ $0 != "Window" }).sorted() { fill(menu(t)) }
        let win = menu("Window")
        win.addItem(withTitle: "Minimize", action: #selector(NSWindow.performMiniaturize(_:)), keyEquivalent: "m"); win.addItem(withTitle: "Close", action: #selector(NSWindow.performClose(_:)), keyEquivalent: "w"); fill(win); NSApp.windowsMenu = win
        NSApp.mainMenu = bar
    }
    /// Text being typed undoes itself; otherwise the open presentation does.
    func undo(_ s: Selector) {
        let typing = (NSApp.keyWindow?.firstResponder as? NSTextView)?.undoManager
        let redo = s == #selector(UndoManager.redo)
        if let t = typing, redo ? t.canRedo : t.canUndo { redo ? t.redo() : t.undo(); return }
        // A window that edits something else, such as a theme, supplies its own undo through its delegate.
        guard let u = NSApp.keyWindow.flatMap({ w in w.delegate?.windowWillReturnUndoManager?(w) }) ?? context.documents.current?.undo else { return }
        if redo { if u.canRedo { u.redo() } } else if u.canUndo { u.undo() }
    }
}

@main enum Main {
    @MainActor static func main() {
        let app = NSApplication.shared, delegate = AppDelegate()
        app.delegate = delegate
        app.setActivationPolicy(option("--snapshot") == nil ? .regular : .accessory)
        withExtendedLifetime(delegate) { app.run() }
    }
}
