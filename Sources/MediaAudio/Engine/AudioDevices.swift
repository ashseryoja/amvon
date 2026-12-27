import CoreAudio
import Combine
import Foundation

struct AudioDevice: Identifiable, Hashable { let id: String; let name: String; let channels: Int }

/// Audio devices that can play. The list follows plugging and unplugging.
@MainActor final class AudioDevices: ObservableObject {
    @Published private(set) var outputs: [AudioDevice] = []
    @Published private(set) var defaultName = ""
    private var listener: AudioObjectPropertyListenerBlock?
    private static let watched: [AudioObjectPropertySelector] = [kAudioHardwarePropertyDevices, kAudioHardwarePropertyDefaultOutputDevice]

    init() {
        reload()
        let l: AudioObjectPropertyListenerBlock = { [weak self] _, _ in MainActor.assumeIsolated { self?.reload() } }
        listener = l
        for s in Self.watched { var a = Self.address(s); AudioObjectAddPropertyListenerBlock(AudioObjectID(kAudioObjectSystemObject), &a, .main, l) }
    }
    func reload() {
        let ids: [AudioObjectID] = Self.array(AudioObjectID(kAudioObjectSystemObject), kAudioHardwarePropertyDevices)
        outputs = ids.compactMap { id in
            let n = Self.channels(id)
            guard n > 0, let uid = Self.string(id, kAudioDevicePropertyDeviceUID), let name = Self.string(id, kAudioObjectPropertyName) else { return nil }
            return AudioDevice(id: uid, name: name, channels: n)
        }.sorted { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
        let d: [AudioObjectID] = Self.array(AudioObjectID(kAudioObjectSystemObject), kAudioHardwarePropertyDefaultOutputDevice)
        defaultName = d.first.flatMap { Self.string($0, kAudioObjectPropertyName) } ?? "None"
    }
    private static func address(_ s: AudioObjectPropertySelector, _ scope: AudioObjectPropertyScope = kAudioObjectPropertyScopeGlobal) -> AudioObjectPropertyAddress {
        AudioObjectPropertyAddress(mSelector: s, mScope: scope, mElement: kAudioObjectPropertyElementMain)
    }
    private static func array(_ id: AudioObjectID, _ s: AudioObjectPropertySelector) -> [AudioObjectID] {
        var a = address(s), size: UInt32 = 0
        guard AudioObjectGetPropertyDataSize(id, &a, 0, nil, &size) == noErr, size > 0 else { return [] }
        var out = [AudioObjectID](repeating: 0, count: Int(size) / MemoryLayout<AudioObjectID>.size)
        return AudioObjectGetPropertyData(id, &a, 0, nil, &size, &out) == noErr ? out : []
    }
    private static func string(_ id: AudioObjectID, _ s: AudioObjectPropertySelector) -> String? {
        var a = address(s), size = UInt32(MemoryLayout<CFString?>.size), out: Unmanaged<CFString>?
        guard AudioObjectGetPropertyData(id, &a, 0, nil, &size, &out) == noErr else { return nil }
        return out?.takeRetainedValue() as String?
    }
    private static func channels(_ id: AudioObjectID) -> Int {
        var a = address(kAudioDevicePropertyStreamConfiguration, kAudioObjectPropertyScopeOutput), size: UInt32 = 0
        guard AudioObjectGetPropertyDataSize(id, &a, 0, nil, &size) == noErr, size > 0 else { return 0 }
        let p = UnsafeMutableRawPointer.allocate(byteCount: Int(size), alignment: MemoryLayout<AudioBufferList>.alignment); defer { p.deallocate() }
        guard AudioObjectGetPropertyData(id, &a, 0, nil, &size, p) == noErr else { return 0 }
        return UnsafeMutableAudioBufferListPointer(p.assumingMemoryBound(to: AudioBufferList.self)).reduce(0) { $0 + Int($1.mNumberChannels) }
    }
}
