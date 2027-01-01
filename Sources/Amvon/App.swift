import AppKit
import SwiftUI
import Combine
import Core
import ProFormat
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
//   --mode <id>                start in this mode;  --window <id>  also open this window ("settings" for settings, "menubar" for the one under the icon)
//   --open <text>              open the first presentation whose name contains the text;  --slide <n>  also present its slide n
//   --play <names>              play these media items, tracks and DJ playlists, with commas between them
//   --tool <id>, --page <id>   choose a tool in the right column, or a page in settings;  --wait <seconds>  before the snapshot
//   --menus                    print the menus, what is grey now and any shortcut used twice, then quit
//   --gallery                  sample content instead of the modules: the design reference
//   --snapshot <file.png>      draw the front window to a picture and quit; nothing appears on outputs;  --size <width>x<height>  of its windows
//   --bench                    measure how smoothly the open presentation scrolls and steps, then quit; see Bench.swift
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
        context.ui.settingsPage = option("--page")
        WindowPlace.isRemembered = isShown
        // Its smallest size follows its panels: see `Shell`.
        let w = make("main", "Amvon", CGSize(width: 1440, height: 860), smallest: CGSize(width: 960, height: 560), Shell(context))
        if !arguments.contains("--bench"), !arguments.contains("--menus") { w.makeKeyAndOrderFront(nil) }
        context.ui.$menuItems.receive(on: DispatchQueue.main).sink { [weak self] _ in self?.buildMenu() }.store(in: &bag)
        if let t = option("--tool") { context.ui.tool = t }
        if let text = option("--open") { openForDevelopment(text) }
        for n in option("--play")?.split(separator: ",").map({ $0.trimmingCharacters(in: .whitespaces) }) ?? [] {
            let lists = context.workspace.media.items
            if let l = lists.first(where: { $0.name == n && $0.dj != nil }) { context.commands.run(.playlist(l.id, .play)) }
            else if let i = lists.flatMap(\.items).first(where: { $0.name == n }) { if i.kind == .audio { context.live.audio = LiveMedia(i) } else { context.live.media = LiveMedia(i) } } else { print("Nothing named “\(n)”") }
        }
        if let kind = option("--edit"), let open = context.editSlide { // a prop or a mask in its own editor window
            let ws = context.workspace, p = ws.props.items.first, m = ws.masks.items.first
            if let (name, data) = kind == "mask" ? m.map({ ($0.name, $0.slide) }) : p.map({ ($0.name, $0.slide) }), let raw = try? WireMessage(data: data) { let had = Set(NSApp.windows); open(name, ProSlide(raw: raw)) { _ in }; edited = NSApp.windows.first { !had.contains($0) } }
        }
        for (i, m) in context.ui.entries(.mode).enumerated() where i < 9 { context.ui.addMenu("View", m.title, key: "\(i + 1)") { [weak self] in self?.context.ui.mode = m.id; self?.open("main") } }
        isReady = true; open(files: waiting); waiting = []
        // Snapshots and measuring leave the menu bar of the Mac alone.
        let isMenuBar = option("--window") == "menubar"
        if isMenuBar || isShown { menuBar = MenuBar(context) }
        if isMenuBar { DispatchQueue.main.asyncAfter(deadline: .now() + 1) { self.windows["menubar"] = self.menuBar?.sample() } } else if let id = option("--window") { open(id) }
        if arguments.contains("--menus") { DispatchQueue.main.asyncAfter(deadline: .now() + 1) { self.printMenus(); exit(0) } }
        if arguments.contains("--bench") { let b = Bench(context, w); bench = b; w.alphaValue = 0; w.ignoresMouseEvents = true; w.orderBack(nil); Task { await b.run() }; return }
        // Runs a menu item by its title once everything is open, to look at what it does.
        if let title = option("--do") { DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { self.context.ui.menuItems.first { $0.title == title }?.action() } }
        if let path = option("--snapshot") { DispatchQueue.main.asyncAfter(deadline: .now() + (option("--wait").flatMap(Double.init) ?? 2)) { self.snapshot(path) } } else if isShown { NSApp.activate() }
    }
    private var isReady = false, waiting: [URL] = [], menuBar: MenuBar?
    /// Files opened from Finder. Edits are saved in the file itself, as with files in a library.
    func application(_ s: NSApplication, open urls: [URL]) { if isReady { open(files: urls) } else { waiting += urls } }
    private func open(files: [URL]) {
        for u in files where u.pathExtension.lowercased() == "pro" {
            do { context.documents.current = try context.documents.document(u); context.ui.mode = "show"; open("main") }
            catch { open("main"); context.ui.notices.post("“\(u.lastPathComponent)” could not be opened. \(error.localizedDescription)") }
        }
    }
    func applicationShouldTerminateAfterLastWindowClosed(_ s: NSApplication) -> Bool { false }
    func applicationShouldHandleReopen(_ s: NSApplication, hasVisibleWindows: Bool) -> Bool { windows["main"]?.makeKeyAndOrderFront(nil); return true }
    func applicationWillTerminate(_ n: Notification) {
        context.saveAll(); modules.forEach { $0.finish() }
    }
    /// Quitting asks only when something would be lost or people would notice.
    func applicationShouldTerminate(_ s: NSApplication) -> NSApplication.TerminateReply {
        guard isShown else { return .terminateNow }
        func ask(_ title: String, _ text: String, _ quit: String) -> Bool {
            let a = NSAlert(); a.messageText = title; a.informativeText = text
            a.addButton(withTitle: "Cancel"); a.addButton(withTitle: quit).hasDestructiveAction = true
            return a.runModal() == .alertSecondButtonReturn
        }
        let lost = context.saveAll()
        if let d = lost.first {
            let name = d.url.deletingPathExtension().lastPathComponent
            guard ask(lost.count == 1 ? "“\(name)” is not saved" : "\(lost.count) presentations are not saved", d.lastError?.localizedDescription ?? "", "Quit without saving") else { context.documents.current = d; context.ui.mode = "show"; open("main"); return .terminateCancel }
        }
        let live = context.live, isSeen = live.audienceEnabled && OutputLayer.allCases.contains { $0 != .audio && live.isActive($0) }, isHeard = [.audio, .media].contains { context.playback?.playback($0)?.isPlaying == true }
        let reasons = [live.isRecording ? "The recording ends." : nil, isSeen ? "The screens go dark." : nil, isHeard ? "What plays now stops." : nil].compactMap { $0 }
        return reasons.isEmpty || ask("Quit Amvon now?", reasons.joined(separator: " "), "Quit") ? .terminateNow : .terminateCancel
    }
    /// Somebody sits in front of it: no snapshot, no measuring.
    private var isShown: Bool { option("--snapshot") == nil && !arguments.contains("--bench") && !arguments.contains("--menus") }
    private func make<V: View>(_ id: String, _ title: String, _ size: CGSize, smallest: CGSize, _ view: V) -> NSWindow {
        let w = NSWindow(contentRect: CGRect(origin: .zero, size: size), styleMask: [.titled, .closable, .miniaturizable, .resizable, .fullSizeContentView], backing: .buffered, defer: false)
        w.title = title; w.titlebarAppearsTransparent = true; w.titleVisibility = .hidden; w.backgroundColor = .black; w.isMovableByWindowBackground = false; w.isReleasedWhenClosed = false; w.appearance = NSAppearance(named: .darkAqua); 
        // Left to itself the hosting view measures the whole interface for its smallest size after every change, however small.
        // The main window sets its own: see `Shell`.
        let v = NSHostingView(rootView: view.environment(\.mediaFinder, context.mediaFinder)); if id == "main" { v.sizingOptions = [] }; w.contentView = v; w.setContentSize(size); w.center()
        w.keepPlace(id == "main" ? "Main" : "Window " + id, smallest: smallest)
        if !isShown { w.alphaValue = 0 } // it is drawn all the same, and nobody sees it flash up
        if !isShown, let s = option("--size")?.split(separator: "x").compactMap({ Double($0) }), s.count == 2 { w.setContentSize(CGSize(width: max(s[0], smallest.width), height: max(s[1], smallest.height))) }
        windows[id] = w
        return w
    }
    func open(_ id: String) {
        if let w = windows[id] { w.makeKeyAndOrderFront(nil); return }
        if id == "settings" { make(id, "Settings", CGSize(width: 860, height: 600), smallest: CGSize(width: 700, height: 420), SettingsRoot(context)).makeKeyAndOrderFront(nil); return }
        guard let e = context.ui.entries(.window).first(where: { $0.id == id }) else { return }
        make(id, e.title, CGSize(width: 1000, height: 680), smallest: CGSize(width: 860, height: 520), WindowRoot(title: e.title, notices: context.ui.notices, content: e.view())).makeKeyAndOrderFront(nil)
    }
    private var edited: NSWindow?, bench: Bench?
    func snapshot(_ path: String) {
        let front = edited ?? option("--window").flatMap { windows[$0] } ?? windows["main"]!, w = front.attachedSheet ?? front
        w.preventsApplicationTerminationWhenModal = false
        w.displayIfNeeded()
        func picture(_ w: NSWindow) -> NSBitmapImageRep? { w.contentView.flatMap { v in v.bitmapImageRepForCachingDisplay(in: v.bounds).map { v.cacheDisplay(in: v.bounds, to: $0); return $0 } } }
        if let rep = picture(w) {
            // Small windows that hang on this one lie over it.
            if let g = NSGraphicsContext(bitmapImageRep: rep) {
                NSGraphicsContext.saveGraphicsState(); NSGraphicsContext.current = g
                for c in w.childWindows ?? [] { picture(c)?.draw(in: c.frame.offsetBy(dx: -w.frame.minX, dy: -w.frame.minY), from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: false, hints: nil) }
                NSGraphicsContext.restoreGraphicsState()
            }
            try? rep.representation(using: .png, properties: [:])?.write(to: URL(fileURLWithPath: path))
        }
        NSApp.terminate(nil)
    }

    private func openForDevelopment(_ text: String) {
        let files = (FileManager.default.enumerator(at: context.workspace.librariesURL, includingPropertiesForKeys: nil)?.compactMap { $0 as? URL } ?? []).filter { $0.pathExtension == "pro" }.sorted { $0.path < $1.path }
        guard let u = files.first(where: { $0.lastPathComponent.localizedCaseInsensitiveContains(text) }), let d = try? context.documents.document(u) else { print("Nothing named like “\(text)”"); return }
        context.documents.current = d
        if let n = option("--slide").flatMap(Int.init), d.sequence().indices.contains(n - 1) { context.commands.run(.slide(presentation: u.path, cue: d.sequence()[n - 1].cue.id)) }
    }
    private func printMenus() {
        var used: [String: [String]] = [:]
        func walk(_ m: NSMenu, _ path: String) {
            m.update() // as when it opens: names and what is grey
            for i in m.items where !i.isSeparatorItem {
                let f = i.keyEquivalentModifierMask, k = i.keyEquivalent, shift = f.contains(.shift) || (k.count == 1 && k != k.lowercased())
                let name = k.isEmpty ? "" : (f.contains(.control) ? "⌃" : "") + (f.contains(.option) ? "⌥" : "") + (shift ? "⇧" : "") + (f.contains(.command) ? "⌘" : "") + (k.unicodeScalars.first.map { $0.value > 0xF700 ? String(format: "key%04X", $0.value) : k.uppercased() } ?? "")
                print("\(path) ▸ \(i.title)\t\(name)\(i.isEnabled ? "" : "\tgrey")"); if !name.isEmpty { used[name, default: []].append("\(path) ▸ \(i.title)") }
                if let s = i.submenu { walk(s, "\(path) ▸ \(i.title)") }
            }
        }
        NSApp.mainMenu?.items.forEach { if let s = $0.submenu { walk(s, s.title) } }
        for (k, v) in used.sorted(by: { $0.key < $1.key }) where v.count > 1 { print("TWICE \(k): \(v.joined(separator: " | "))") }
    }

    // MARK: Menu
    func buildMenu() {
        let bar = NSMenu()
        func menu(_ t: String) -> NSMenu { let i = NSMenuItem(), m = NSMenu(title: t); i.submenu = m; bar.addItem(i); return m }
        let app = menu("Amvon")
        app.addItem(withTitle: "About Amvon", action: #selector(NSApplication.orderFrontStandardAboutPanel(_:)), keyEquivalent: ""); app.addItem(.separator())
        app.addItem(ActionItem("Settings…", ",", .command) { [weak self] in self?.open("settings") }); app.addItem(.separator())
        app.addItem(withTitle: "Hide Amvon", action: #selector(NSApplication.hide(_:)), keyEquivalent: "h"); app.addItem(withTitle: "Quit Amvon", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
        var custom = Dictionary(grouping: context.ui.menuItems, by: \.menu)
        func fill(_ m: NSMenu) { custom.removeValue(forKey: m.title)?.forEach { m.addItem(ActionItem($0)) } }
        fill(menu("File"))
        let edit = menu("Edit")
        edit.addItem(ActionItem("Undo", "z", .command) { [weak self] in self?.undo(#selector(UndoManager.undo)) }); edit.addItem(ActionItem("Redo", "z", [.command, .shift]) { [weak self] in self?.undo(#selector(UndoManager.redo)) }); edit.addItem(.separator())
        for (t, a, k) in [("Cut", #selector(NSText.cut(_:)), "x"), ("Copy", #selector(NSText.copy(_:)), "c"), ("Paste", #selector(NSText.paste(_:)), "v"), ("Select All", #selector(NSText.selectAll(_:)), "a")] { edit.addItem(withTitle: t, action: a, keyEquivalent: k) }
        fill(edit)
        let order = ["View", "Presentation", "Media", "Actions", "Screens"]
        for t in order.filter({ custom[$0] != nil }) + custom.keys.filter({ $0 != "Window" && !order.contains($0) }).sorted() { fill(menu(t)) }
        let win = menu("Window")
        win.addItem(withTitle: "Minimize", action: #selector(NSWindow.performMiniaturize(_:)), keyEquivalent: "m"); win.addItem(withTitle: "Close", action: #selector(NSWindow.performClose(_:)), keyEquivalent: "w"); fill(win); NSApp.windowsMenu = win
        NSApp.mainMenu = bar
    }
    /// Text being typed undoes itself, and a window with changes of its own those. In the main window it is whatever was changed last there.
    func undo(_ s: Selector) {
        let typing = (NSApp.keyWindow?.firstResponder as? NSTextView)?.undoManager
        let redo = s == #selector(UndoManager.redo)
        if let t = typing, redo ? t.canRedo : t.canUndo { redo ? t.redo() : t.undo(); return }
        guard let w = NSApp.keyWindow else { return }
        if let u = w.delegate?.windowWillReturnUndoManager?(w) { if redo { if u.canRedo { u.redo() } } else if u.canUndo { u.undo() }; return }
        // A window without an undo must not change the presentation behind it, and neither must a page that does not show it.
        guard w === windows["main"], context.ui.mode == "show" || context.ui.mode == "edit" else { return NSSound.beep() }
        let open = context.documents.current?.undo
        if !(redo ? context.undo.redo(with: open) : context.undo.undo(with: open)) { NSSound.beep() }
    }
}

@main enum Main {
    @MainActor static func main() {
        let app = NSApplication.shared, delegate = AppDelegate()
        app.delegate = delegate
        app.setActivationPolicy(option("--snapshot") == nil && !arguments.contains("--bench") && !arguments.contains("--menus") ? .regular : .accessory)
        withExtendedLifetime(delegate) { app.run() }
    }
}
