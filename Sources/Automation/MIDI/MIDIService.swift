import Foundation
import CoreMIDI
import Core

struct MIDIMapping: Codable, Equatable, Identifiable, Sendable {
    var id = UUID(); var isOn = true; var device: String?; var channel: Int?; var kind: MIDIMessage.Kind; var number: Int; var command: Command?
    func matches(_ m: MIDIMessage, from device: String) -> Bool {
        isOn && kind == m.kind && number == m.number && (channel == nil || channel == m.channel) && (self.device == nil || self.device == device)
    }
}
struct MIDISettings: Codable, Equatable, Sendable {
    var isOn = false, mappings: [MIDIMapping] = []
    /// Kept by name, so a device is recognised after it is plugged in again.
    var mutedInputs: Set<String> = [], outputs: Set<String> = []
}

/// Devices, input and output. A virtual port called “Amvon” lets other programs on this Mac connect without extra drivers.
@MainActor final class MIDIService: ObservableObject {
    struct Device: Identifiable, Equatable { let endpoint: MIDIEndpointRef, name: String; var id: MIDIEndpointRef { endpoint } }
    @Published private(set) var inputs: [Device] = []
    @Published private(set) var outputs: [Device] = []
    @Published private(set) var error: String?
    @Published private(set) var lastReceived: (text: String, device: String)?
    /// Takes the next usable message instead of running what it is mapped to.
    @Published var learn: ((MIDIMessage, String) -> Void)?
    var settings = MIDISettings() { didSet { if settings != oldValue { settings.isOn ? start() : stop(); connect() } } }
    var run: (Command) -> Void = { _ in }
    var received: (MIDIMessage) -> Void = { _ in }

    private var client = MIDIClientRef(), input = MIDIPortRef(), output = MIDIPortRef(), virtualIn = MIDIEndpointRef(), virtualOut = MIDIEndpointRef()
    private var connected: [MIDIEndpointRef: UnsafeMutableRawPointer] = [:], held: Set<String> = []
    private let virtualName: String
    init(virtualName: String = "Amvon") { self.virtualName = virtualName }

    private func start() {
        guard client == 0 else { return }
        func check(_ r: OSStatus, _ what: String) -> Bool { if r != noErr { error = "MIDI could not \(what) (code \(r))." }; return r == noErr }
        error = nil
        guard check(MIDIClientCreateWithBlock("Amvon" as CFString, &client, { [weak self] n in
            // The list may have changed for any of several reasons; reading it again covers them all.
            if [.msgSetupChanged, .msgObjectAdded, .msgObjectRemoved, .msgPropertyChanged].contains(n.pointee.messageID) { DispatchQueue.main.async { MainActor.assumeIsolated { self?.connect() } } }
        }), "start") else { client = 0; return }
        let readers = Readers()
        let read: MIDIReceiveBlock = { [weak self] list, source in
            let from = source.map { MIDIEndpointRef(UInt(bitPattern: $0)) } ?? 0
            let all = readers.messages(list, from: from)
            guard !all.isEmpty else { return }
            DispatchQueue.main.async { MainActor.assumeIsolated { guard let self else { return }; for m in all { self.handle(m, from: self.inputs.first { $0.endpoint == from }?.name ?? self.virtualName) } } }
        }
        guard check(MIDIInputPortCreateWithProtocol(client, "Input" as CFString, ._1_0, &input, read), "open its input"), check(MIDIOutputPortCreate(client, "Output" as CFString, &output), "open its output") else { stop(); return }
        _ = check(MIDIDestinationCreateWithProtocol(client, virtualName as CFString, ._1_0, &virtualIn, read), "create its virtual input")
        _ = check(MIDISourceCreateWithProtocol(client, virtualName as CFString, ._1_0, &virtualOut), "create its virtual output")
    }
    private func stop() {
        if client != 0 { MIDIClientDispose(client) }
        client = 0; input = 0; output = 0; virtualIn = 0; virtualOut = 0; connected = [:]; inputs = []; outputs = []; held = []; learn = nil
    }
    private func connect() {
        guard client != 0 else { return }
        func name(_ e: MIDIEndpointRef) -> String { var s: Unmanaged<CFString>?; MIDIObjectGetStringProperty(e, kMIDIPropertyDisplayName, &s); return s?.takeRetainedValue() as String? ?? "MIDI device" }
        let ins = (0..<MIDIGetNumberOfSources()).map(MIDIGetSource).filter { $0 != 0 && $0 != virtualOut }.map { Device(endpoint: $0, name: name($0)) }
        let outs = (0..<MIDIGetNumberOfDestinations()).map(MIDIGetDestination).filter { $0 != 0 && $0 != virtualIn }.map { Device(endpoint: $0, name: name($0)) }
        if ins != inputs { inputs = ins }
        if outs != outputs { outputs = outs }
        let wanted = Set(ins.filter { !settings.mutedInputs.contains($0.name) }.map(\.endpoint))
        for e in Set(connected.keys).subtracting(wanted) { MIDIPortDisconnectSource(input, e); connected[e] = nil }
        for e in wanted where connected[e] == nil {
            let tag = UnsafeMutableRawPointer(bitPattern: UInt(e))!
            if MIDIPortConnectSource(input, e, tag) == noErr { connected[e] = tag }
        }
    }
    func handle(_ m: MIDIMessage, from device: String) {
        received(m)
        guard [.note, .control, .program].contains(m.kind) else { return }
        // A pedal or fader sends many values; it acts once, when it passes the middle.
        var fires = true
        if m.kind == .control { let key = "\(device)/\(m.channel)/\(m.number)"; fires = m.value >= 64 ? held.insert(key).inserted : { held.remove(key); return false }() }
        lastReceived = (m.title, device)
        guard fires else { return }
        if let l = learn { learn = nil; l(m, device); return }
        for x in settings.mappings where x.matches(m, from: device) { if let c = x.command { run(c) } }
    }
    @discardableResult func send(_ bytes: [UInt8]) -> Bool {
        guard client != 0, let parts = MIDIMessage.split(bytes) else { return false }
        let targets = outputs.filter { settings.outputs.contains($0.name) }
        for p in parts {
            for chunk in stride(from: 0, to: UMP.words(p).count, by: 2).map({ Array(UMP.words(p).dropFirst($0).prefix(2)) }) {
                var list = MIDIEventList()
                let packet = MIDIEventListInit(&list, ._1_0)
                _ = MIDIEventListAdd(&list, MemoryLayout<MIDIEventList>.size, packet, 0, chunk.count, chunk)
                for t in targets { MIDISendEventList(output, t.endpoint, &list) }
                MIDIReceivedEventList(virtualOut, &list)
            }
        }
        return true
    }
}

/// One reader per device, because a long message arrives in several parts. Called on CoreMIDI's own thread.
private final class Readers: @unchecked Sendable {
    private let lock = NSLock()
    private var all: [MIDIEndpointRef: UMP] = [:]
    func messages(_ list: UnsafePointer<MIDIEventList>, from e: MIDIEndpointRef) -> [MIDIMessage] {
        lock.lock(); defer { lock.unlock() }
        return list.unsafeSequence().flatMap { all[e, default: UMP()].messages(Array($0.words())) }
    }
}
