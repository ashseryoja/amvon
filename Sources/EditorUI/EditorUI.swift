import AppKit
import Core
import ProFormat
import Render
import SwiftUI

@MainActor public final class EditorUIModule: FeatureModule {
    public static let title = "EditorUI"
    private var windows: [NSWindow] = []
    let quick = QuickEdit()
    public init() {}
    public func activate(_ context: AppContext) {
        let ui = context.ui
        ui.add(.mode, id: "edit", title: "Edit", symbol: "square.and.pencil", order: 2) { EditMode(context) }
        ui.add(.toolbar, id: "quickStyle", title: "Quick text style", symbol: "textformat.alt", order: 20) { QuickStyleButton(context) }
        ui.add(.window, id: "themes", title: "Themes", symbol: "paintpalette", order: 30) { ThemeWindow(context) }
        ui.addMenu("Window", "Themes") { [weak ui] in ui?.openWindow("themes") }
        context.editSlide = { [weak self, weak context] title, slide, save in if let context { self?.open(title, slide, context, save) } }
        context.quickEdit = { [quick, weak context] cue, doc, place, room, window in if let context { quick.open(cue, doc, over: place, within: room, in: window, context) } }
        // The menu lists what can be done to objects only while there are objects to do it to.
        EditorFocus.shared.changed = { [weak ui] e in
            DispatchQueue.main.async { ui?.setMenu("Object", owner: "editor", items: e == nil ? [] : EditorCommand.menu.map { i in (i.title, i.key, i.mods, { EditorFocus.shared.editor.map(i.isEnabled) ?? false }, { EditorCommand.perform(i) }) }) }
        }
    }
    /// A window for one slide kept somewhere else, such as a prop or a mask.
    func open(_ title: String, _ slide: ProSlide, _ c: AppContext, _ save: @escaping (ProSlide) -> Void) {
        let host = SingleHost(title, slide, save: save), editor = SlideEditor(c, host)
        let w = NSWindow(contentRect: CGRect(x: 0, y: 0, width: 1060, height: 680), styleMask: [.titled, .closable, .miniaturizable, .resizable, .fullSizeContentView], backing: .buffered, defer: false)
        w.title = title; w.titlebarAppearsTransparent = true; w.titleVisibility = .hidden; w.backgroundColor = .black; w.isReleasedWhenClosed = false; w.appearance = NSAppearance(named: .darkAqua)
        w.contentView = NSHostingView(rootView: SlideWindow(title: title, editor: editor, host: host).environment(\.mediaFinder, c.mediaFinder)); w.setContentSize(CGSize(width: 1060, height: 680)); w.center(); w.keepPlace("Slide", smallest: CGSize(width: 760, height: 480))
        windows.removeAll { !$0.isVisible }; windows.append(w); w.makeKeyAndOrderFront(nil)
    }
}
struct SlideWindow: View {
    let title: String, editor: SlideEditor, host: SingleHost
    var body: some View {
        VStack(spacing: 0) {
            Text(title).font(DS.display(13)).frame(maxWidth: .infinity).frame(height: 40)
            EditorPanes(editor: editor).dsPanel().padding([.horizontal, .bottom], 8)
        }.background(DS.bg).ignoresSafeArea().tint(.white).foregroundStyle(DS.ink).font(DS.body).preferredColorScheme(.dark)
            .background(WindowUndo { host.undo }).onDisappear { editor.endTyping(); editor.flush() }
    }
}
