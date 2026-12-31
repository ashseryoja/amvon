import AppKit
import Combine
import Core
import ProFormat

struct NetworkSettings: Codable, Equatable, Sendable {
    /// Empty interface means every network this Mac is on.
    var isOn = false, port: UInt16 = 8420, interface = ""
}
/// Everything this module remembers, in one file next to the other settings.
struct AutomationSettings: Codable, Equatable {
    var network = NetworkSettings(), access = AccessRecord(), midi = MIDISettings(), osc = OSCSettings(), timecode = TimecodeSettings(), scheduleLimit = 300.0
}

/// Owns the services and keeps them in step with the settings.
@MainActor final class AutomationModel: ObservableObject {
    let context: AppContext, api: RemoteAPI, midi = MIDIService(), osc = OSCService(), timecode: TimecodeService, player: TimelinePlayer, scheduler: Scheduler, recorder: ActionRecorder
    let auth: Auth, server: NetworkServer
    /// The calendar and the lines of the MIDI page as their windows change them, each with an undo of its own.
    let events: EditedList<ScheduledEvent>, midiUndo = UndoHub()
    private let saved: Store<AutomationSettings>
    @Published var settings: AutomationSettings { didSet { if settings != oldValue { saved.items = [settings]; apply(oldValue) } } }
    @Published private(set) var serverState = NetworkServer.State.stopped
    @Published private(set) var sockets: [UUID: Int] = [:]
    @Published private(set) var interfaces: [NetworkInterface] = []
    /// Codes made since the app started. They are not on disk, only their hashes are.
    @Published private(set) var codes: [Role: String] = [:]
    @Published private(set) var lastOSCError: String?
    private var bag: Set<AnyCancellable> = [], activity: NSObjectProtocol?, networkWatch: Timer?

    init(_ c: AppContext) {
        context = c; api = RemoteAPI(c); timecode = TimecodeService(c.live); recorder = ActionRecorder(c); player = TimelinePlayer(c, recorder: recorder)
        saved = c.workspace.list("automation")
        let s = saved.items.first ?? AutomationSettings()
        settings = s; auth = Auth(s.access); server = NetworkServer(auth: auth)
        scheduler = Scheduler(c.workspace.list("schedule"), limit: s.scheduleLimit); events = EditedList(scheduler.store, "event", UndoHub())
        interfaces = NetworkInterface.all()
        connect()
        if s.network.isOn { startServer() }
        midi.settings = s.midi; osc.apply(s.osc); timecode.settings = s.timecode; keepAwake()
        saved.replaced.sink { [weak self] in if let s = self?.saved.items.first { self?.midiUndo.lists.removeAllActions(); self?.settings = s } }.store(in: &bag)
        scheduler.check()
    }
    private func connect() {
        let api = api, server = server
        auth.changed = { [weak self] r in DispatchQueue.main.async { MainActor.assumeIsolated { self?.settings.access = r } } }
        server.handler = { r, d in await api.handle(r, d) }
        server.socketHandler = { t, d in await api.handle(socket: t, d) }
        server.stateChanged = { [weak self] s in DispatchQueue.main.async { MainActor.assumeIsolated { self?.serverState = s } } }
        server.socketsChanged = { [weak self] s in DispatchQueue.main.async { MainActor.assumeIsolated { self?.sockets = s; api.isWatched = !s.isEmpty } } }
        api.publish = { server.publish($0, $1) }

        let run: (Command) -> Void = { [weak self] in self?.context.commands.run($0) }
        midi.run = run
        midi.received = { [weak self] in self?.timecode.midi($0) }
        osc.receive = { [weak self] m in
            guard let self, let a = m.action() else { self?.lastOSCError = "\(m.address) is not a known address"; return }
            do { try self.api.actions.run(a); self.lastOSCError = nil } catch { self.lastOSCError = (error as? ActionError)?.message }
        }
        timecode.changed = { [weak self] t in if self?.timecode.settings.isFollowed == true { self?.player.follow(t) } }
        scheduler.run = { [weak self] in self?.context.commands.run($0) ?? false }
        scheduler.title = { [weak c = context] x in c.map { x.title(in: $0) } ?? "" }
        timecode.$settings.dropFirst().receive(on: DispatchQueue.main).sink { [weak self] in self?.settings.timecode = $0 }.store(in: &bag)
        scheduler.$limit.dropFirst().receive(on: DispatchQueue.main).sink { [weak self] in self?.settings.scheduleLimit = $0 }.store(in: &bag)
        Publishers.MergeMany(player.$isPlaying.map { _ in }.eraseToAnyPublisher(), scheduler.$next.map { _ in }.eraseToAnyPublisher(), timecode.$state.map { _ in }.eraseToAnyPublisher()).receive(on: DispatchQueue.main).sink { [weak self] in self?.keepAwake() }.store(in: &bag)
        context.commands.register { [weak self] c in
            guard let self else { return false }
            switch c {
            case .midi(let b): return self.midi.send(b)
            case .timeline(let p, let on): return self.player.handle(URL(fileURLWithPath: p), play: on)
            default: return false
            }
        }
        // Wi-Fi may come and go; a chosen network is picked up again when it returns.
        networkWatch = .scheduledTimer(withTimeInterval: 10, repeats: true) { [weak self] _ in MainActor.assumeIsolated { self?.checkNetworks() } }
    }
    /// Changes the lines that say what notes and buttons do. `key` as in `UndoHub.change`.
    func editLines(_ name: String, as key: String? = nil, _ change: (inout [MIDIMapping]) -> Void) {
        let old = settings.midi.mappings; var new = old; change(&new)
        midiUndo.change(name, as: key, from: old, to: new) { [weak self] in self?.settings.midi.mappings = $0 }
    }
    private func apply(_ old: AutomationSettings) {
        if settings.network != old.network { settings.network.isOn ? startServer() : server.stop() }
        if settings.midi != old.midi { midi.settings = settings.midi }
        if settings.osc != old.osc { osc.apply(settings.osc) }
        keepAwake()
    }
    /// Without this macOS slows timers down while the window is hidden, and cues would come late.
    private func keepAwake() {
        let needed = settings.network.isOn || settings.osc.isOn || settings.midi.isOn || player.isPlaying || timecode.isOn || scheduler.next != nil
        if needed, activity == nil { activity = ProcessInfo.processInfo.beginActivity(options: .userInitiatedAllowingIdleSystemSleep, reason: "Remote control and scheduled commands") }
        else if !needed, let a = activity { ProcessInfo.processInfo.endActivity(a); activity = nil }
    }
    private func checkNetworks() {
        let now = NetworkInterface.all()
        guard now != interfaces else { return }
        func address(_ l: [NetworkInterface], _ n: String) -> String? { l.first { $0.name == n }?.address }
        let old = interfaces; interfaces = now
        let n = settings.network, o = settings.osc
        if n.isOn, !n.interface.isEmpty, address(old, n.interface) != address(now, n.interface) { startServer() }
        if o.isOn, address(old, o.interface) != address(now, o.interface) { osc.apply(o, interfaces: now) }
    }
    func startServer() {
        if !auth.isReady { newCode(.control) }
        let n = settings.network
        server.names = Set([NetworkInterface.localName].compactMap { $0 })
        if n.interface.isEmpty { server.start(address: nil, port: n.port) }
        else if let i = interfaces.first(where: { $0.name == n.interface }) { server.start(address: i.address, port: n.port) }
        else { server.stop(); DispatchQueue.main.async { self.serverState = .failed("The chosen network is not connected now.") } }
    }
    // MARK: Access
    func newCode(_ r: Role) { let c = StoredSecret.newCode(); auth.set(StoredSecret(c, isCode: true), for: r); codes[r] = c }
    func setPassword(_ p: String, _ r: Role) { auth.set(StoredSecret(p, isCode: false), for: r); codes[r] = nil }
    func turnOff(_ r: Role) { auth.set(nil, for: r); codes[r] = nil; auth.revoke(Set(auth.snapshot.devices.filter { $0.role == r }.map(\.id))) }
    /// Addresses people can type on a phone, the friendly one last.
    var addresses: [String] {
        guard case .running(let port) = serverState else { return [] }
        let n = settings.network.interface, all = interfaces.filter { n.isEmpty ? !$0.isLocal : $0.name == n }
        let list = all.map { "http://\($0.address):\(port)/" }
        return (list.isEmpty ? ["http://127.0.0.1:\(port)/"] : list) + (n == "lo0" ? [] : NetworkInterface.localName.map { ["http://\($0):\(port)/"] } ?? [])
    }
}
