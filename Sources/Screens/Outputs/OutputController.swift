import AppKit
import Combine
import Core
import ProFormat
import Render

struct ScreensPreferences: Codable, Equatable {
    var turnsOnAudience = false, turnsOnStage = false
    /// Keys on an output window: Escape turns outputs off, arrows and Space change slides.
    var controlsSlidesFromOutputs = true
    var hasStartingLayouts = false
    var lookID: UUID?, editedLook: LookSpec?
    init() {}
    init(from d: Decoder) throws {
        let c = try d.container(keyedBy: CodingKeys.self)
        turnsOnAudience = try c.decodeIfPresent(Bool.self, forKey: .turnsOnAudience) ?? false; turnsOnStage = try c.decodeIfPresent(Bool.self, forKey: .turnsOnStage) ?? false
        controlsSlidesFromOutputs = try c.decodeIfPresent(Bool.self, forKey: .controlsSlidesFromOutputs) ?? true; hasStartingLayouts = try c.decodeIfPresent(Bool.self, forKey: .hasStartingLayouts) ?? false
        lookID = try c.decodeIfPresent(UUID.self, forKey: .lookID); editedLook = try c.decodeIfPresent(LookSpec.self, forKey: .editedLook)
    }
}

/// Keeps the real output windows in step with the screens, the displays and the Audience and Stage switches.
@MainActor final class OutputController: ObservableObject {
    enum CoverAnswer { case cover, window, keepFree }
    @Published private(set) var plan = OutputPlan()
    @Published private(set) var displays: [DisplayInfo] = []
    @Published private(set) var patterns: [UUID: TestPattern] = [:]
    let context: AppContext
    private let source: DisplaySource, presenter: OutputPresenter
    /// Displays showing one of the operator's windows.
    private let occupied: () -> Set<UInt32>
    /// Asks before covering such a display. The answer may come later; until then the output stays off.
    private let ask: (OutputPlan.Item?, DisplayInfo, @escaping (CoverAnswer) -> Void) -> Void
    private(set) var windows: [OutputPlan.Key: any OutputPresenting] = [:]
    /// Who receives the NDI signals.
    let signals = SignalStates()
    private var allowed: Set<UInt32> = [], asking: Set<UInt32> = [], declined: Set<UInt32> = [], dismissed: Set<OutputPlan.Key> = []
    private var awake: NSObjectProtocol?, bag: Set<AnyCancellable> = [], isScheduled = false
    var controlsSlides: () -> Bool = { true }
    /// Called when outputs were turned on but no screen has anywhere to go.
    var needsSetup: () -> Void = {}
    /// What would happen with everything on: tells the setup window about missing displays before the show does.
    @Published private(set) var check = OutputPlan()

    init(_ c: AppContext, source: DisplaySource? = nil, presenter: OutputPresenter? = nil, occupied: (() -> Set<UInt32>)? = nil, ask: ((OutputPlan.Item?, DisplayInfo, @escaping (CoverAnswer) -> Void) -> Void)? = nil) {
        context = c
        self.source = source ?? SystemDisplays(); self.presenter = presenter ?? SystemPresenter(signals)
        self.occupied = occupied ?? Self.operatorDisplays; self.ask = ask ?? Self.askWithAlert
        displays = self.source.displays
        check = OutputPlan.make(c.workspace.screens.items, displays: displays, audience: true, stage: true)
        self.source.changed.sink { [weak self] in self?.apply() }.store(in: &bag)
        c.live.$audienceEnabled.dropFirst().removeDuplicates().sink { [weak self] on in if !on { self?.forgetAnswers() }; self?.schedule() }.store(in: &bag)
        c.live.$stageEnabled.dropFirst().removeDuplicates().sink { [weak self] on in if !on { self?.forgetAnswers() }; self?.schedule() }.store(in: &bag)
        c.workspace.screens.$items.dropFirst().sink { [weak self] _ in self?.schedule() }.store(in: &bag)
    }
    private func schedule() {
        guard !isScheduled else { return }
        isScheduled = true
        DispatchQueue.main.async { [weak self] in MainActor.assumeIsolated { self?.isScheduled = false; self?.apply() } }
    }
    private func forgetAnswers() { allowed = []; declined = []; dismissed = [] }

    /// Opens, moves and closes windows until they match the plan. Doing it again changes nothing.
    func apply() {
        let now = source.displays
        if now != displays { displays = now; if isIdentifying { labels.forEach { $0.orderOut(nil) }; showLabels() } }
        let live = context.live
        let new = OutputPlan.make(context.workspace.screens.items, displays: now, audience: live.audienceEnabled, stage: live.stageEnabled, occupied: occupied(), allowed: allowed)
        let wanted = new.items.filter { !dismissed.contains($0.key) }
        for (k, w) in windows where !wanted.contains(where: { $0.key == k }) { w.close(); windows[k] = nil }
        for i in wanted {
            if let w = windows[i.key], sameKind(i, k: i.key) { w.update(i) } else {
                windows[i.key]?.close()
                windows[i.key] = presenter.present(i, context: context, closed: { [weak self] in self?.userClosed(i.key) }, key: { [weak self] in self?.handle($0) ?? false })
            }
            windows[i.key]?.show(patterns[i.key.screen])
        }
        if new != plan { plan = new }
        let all = OutputPlan.make(context.workspace.screens.items, displays: now, audience: true, stage: true, occupied: occupied(), allowed: allowed)
        if all != check { check = all }
        // A red switch in the toolbar means people see something. Without any output that would be untrue. A display that was unplugged is waited for.
        for isStage in [false, true] where isStage ? live.stageEnabled : live.audienceEnabled {
            let ids = Set(context.workspace.screens.items.filter { $0.isStage == isStage }.map(\.id)), waits = new.problems.contains { p in
                guard ids.contains(p.key.screen) else { return false }
                switch p.kind { case .disconnected: return true; case .coversOperator(let d): return !declined.contains(d.id); default: return false }
            }
            guard !waits, !new.items.contains(where: { $0.isStage == isStage }) else { continue }
            let wasDeclined = new.problems.contains { if case .coversOperator = $0.kind { ids.contains($0.key.screen) } else { false } }
            if isStage { live.stageEnabled = false } else { live.audienceEnabled = false }
            if !wasDeclined { needsSetup() }
        }
        keepAwake(live.audienceEnabled || live.stageEnabled)
        for p in new.problems { if case .coversOperator(let d) = p.kind { confirmCovering(d) } }
    }
    private func sameKind(_ i: OutputPlan.Item, k: OutputPlan.Key) -> Bool { plan.items.first { $0.key == k }.map { $0.place.isSameSort(as: i.place) } ?? false }

    private func confirmCovering(_ d: DisplayInfo) {
        guard !asking.contains(d.id), !declined.contains(d.id) else { return }
        asking.insert(d.id)
        ask(nil, d) { [weak self] answer in
            guard let self else { return }
            self.asking.remove(d.id)
            switch answer {
            case .cover: self.allowed.insert(d.id)
            case .keepFree: self.declined.insert(d.id)
            case .window:
                self.context.workspace.screens.items = self.context.workspace.screens.items.map { s in
                    var s = s
                    for i in s.outputs.indices where s.outputs[i].display(in: self.displays)?.id == d.id && (s.isStage ? self.context.live.stageEnabled : self.context.live.audienceEnabled) { s.outputs[i].kind = .window }
                    return s
                }
            }
            self.apply()
        }
    }
    /// Lets the operator change their mind from the setup window.
    func askAgain(_ d: DisplayInfo) { declined.remove(d.id); apply() }

    private func userClosed(_ k: OutputPlan.Key) {
        windows[k] = nil; dismissed.insert(k)
        // The last window of its kind was closed: the switch in the toolbar must not claim otherwise.
        let isStage = context.workspace.screens.items.first { $0.id == k.screen }?.isStage ?? false
        if !plan.items.contains(where: { $0.isStage == isStage && windows[$0.key] != nil }) { if isStage { context.live.stageEnabled = false } else { context.live.audienceEnabled = false } }
    }
    /// The emergency exit: closes every output at once, without waiting for anything.
    func turnEverythingOff() {
        windows.values.forEach { $0.close() }; windows = [:]
        context.live.audienceEnabled = false; context.live.stageEnabled = false
        forgetAnswers(); apply()
    }
    /// Takes the NDI signals off the network before the program ends.
    func closeSignals() { for (k, w) in windows { if let s = w as? SignalOutput { s.closeAndWait(); windows[k] = nil } } }
    private func handle(_ e: NSEvent) -> Bool {
        if e.keyCode == 53 { turnEverythingOff(); return true }
        guard controlsSlides() else { return false }
        switch e.keyCode {
        case 49, 124, 125, 121: return context.commands.run(.nextSlide) // Space, right, down, page down
        case 123, 126, 116: return context.commands.run(.previousSlide)
        default: return false
        }
    }
    private func keepAwake(_ on: Bool) {
        if on, awake == nil { awake = ProcessInfo.processInfo.beginActivity(options: [.userInitiated, .idleDisplaySleepDisabled, .idleSystemSleepDisabled], reason: "Outputs are on") }
        else if !on, let a = awake { ProcessInfo.processInfo.endActivity(a); awake = nil }
    }
    var isKeepingAwake: Bool { awake != nil }

    // MARK: Setup aids
    func setPattern(_ p: TestPattern?, on screen: UUID) { patterns[screen] = p; for (k, w) in windows where k.screen == screen { w.show(p) } }
    private var labels: [NSWindow] = [], closing: AnyCancellable?
    /// The numbers stay until they are switched off or the setup window closes.
    @Published private(set) var isIdentifying = false
    func keepIdentifying(_ on: Bool) {
        guard on != isIdentifying else { return }
        isIdentifying = on; labels.forEach { $0.orderOut(nil) }; labels = []; closing = nil
        guard on else { return }
        showLabels()
        closing = NotificationCenter.default.publisher(for: NSWindow.willCloseNotification).filter { ($0.object as? NSWindow)?.styleMask.contains(.titled) == true }.sink { [weak self] _ in self?.keepIdentifying(false) }
    }
    /// Shows a number on every display for a moment.
    func identify() {
        guard !isIdentifying else { return }
        labels.forEach { $0.orderOut(nil) }; showLabels()
        let shown = labels
        DispatchQueue.main.asyncAfter(deadline: .now() + 3) { shown.forEach { $0.orderOut(nil) } }
    }
    /// Small, and they let clicks through.
    private func showLabels() {
        labels = displays.enumerated().map { i, d in
            let size = CGSize(width: 340, height: 210), v = NSHostingViewLabel(number: i + 1, name: d.name, detail: d.summary)
            let w = NSPanel(contentRect: CGRect(x: d.frame.midX - size.width / 2, y: d.frame.midY - size.height / 2, width: size.width, height: size.height), styleMask: [.borderless, .nonactivatingPanel], backing: .buffered, defer: false)
            w.level = .screenSaver + 1; w.isOpaque = false; w.backgroundColor = .clear; w.ignoresMouseEvents = true; w.isReleasedWhenClosed = false; w.contentView = v; w.collectionBehavior = [.canJoinAllSpaces, .stationary]
            w.orderFrontRegardless()
            return w
        }
    }

    // MARK: Asking
    private static func operatorDisplays() -> Set<UInt32> {
        Set(NSApp.windows.filter { !($0 is OutputWindow) && $0.isVisible && !$0.isMiniaturized && $0.styleMask.contains(.titled) }.compactMap { ($0.screen?.deviceDescription[NSDeviceDescriptionKey("NSScreenNumber")] as? NSNumber)?.uint32Value })
    }
    private static func askWithAlert(_ i: OutputPlan.Item?, _ d: DisplayInfo, _ done: @escaping (CoverAnswer) -> Void) {
        let a = NSAlert()
        a.messageText = "Cover “\(d.name)”?"
        a.informativeText = "An output is assigned to the display you are working on. It would hide Amvon until you press Escape."
        a.addButton(withTitle: "Keep it free"); a.addButton(withTitle: "Use a window"); a.addButton(withTitle: "Cover it")
        a.buttons[2].hasDestructiveAction = true
        let answer: (NSApplication.ModalResponse) -> Void = { r in done(r == .alertThirdButtonReturn ? .cover : r == .alertSecondButtonReturn ? .window : .keepFree) }
        if let w = NSApp.windows.first(where: { !($0 is OutputWindow) && $0.isVisible && $0.styleMask.contains(.titled) }) { a.beginSheetModal(for: w, completionHandler: answer) } else { answer(a.runModal()) }
    }
}

/// The card shown while identifying displays.
private final class NSHostingViewLabel: NSView {
    private let text: NSAttributedString
    init(number: Int, name: String, detail: String) {
        let p = NSMutableParagraphStyle(); p.alignment = .center
        let t = NSMutableAttributedString(string: "\(number)\n", attributes: [.font: NSFont.systemFont(ofSize: 96, weight: .semibold), .foregroundColor: NSColor.white, .paragraphStyle: p])
        t.append(NSAttributedString(string: "\(name)\n", attributes: [.font: NSFont.systemFont(ofSize: 17, weight: .medium), .foregroundColor: NSColor.white, .paragraphStyle: p]))
        t.append(NSAttributedString(string: detail, attributes: [.font: NSFont.systemFont(ofSize: 13), .foregroundColor: NSColor(white: 0.7, alpha: 1), .paragraphStyle: p]))
        text = t
        super.init(frame: CGRect(x: 0, y: 0, width: 340, height: 210))
    }
    required init?(coder: NSCoder) { fatalError("not used") }
    override func draw(_ r: NSRect) {
        NSColor(white: 0.05, alpha: 0.94).setFill(); NSBezierPath(roundedRect: bounds, xRadius: 20, yRadius: 20).fill()
        let h = text.boundingRect(with: bounds.size, options: .usesLineFragmentOrigin).height
        text.draw(in: CGRect(x: 0, y: (bounds.height - h) / 2, width: bounds.width, height: h))
    }
}
