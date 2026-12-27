import AppKit
import Combine
import Core
import ProFormat

/// A display connected to this Mac.
struct DisplayInfo: Equatable, Identifiable, Sendable {
    var id: UInt32, uuid: String?, name: String
    /// Position among all displays, in points, with the origin at the bottom left of the main one.
    var frame: CGRect
    var pixels: CGSize, refresh: Double, isMain: Bool
    var summary: String { "\(Int(pixels.width)) × \(Int(pixels.height))" + (refresh > 0 ? ", \(Int(refresh.rounded())) Hz" : "") }
}

@MainActor protocol DisplaySource: AnyObject {
    var displays: [DisplayInfo] { get }
    /// Sent after a display was connected, removed or rearranged, and after the Mac woke up.
    var changed: PassthroughSubject<Void, Never> { get }
}

@MainActor final class SystemDisplays: DisplaySource {
    let changed = PassthroughSubject<Void, Never>()
    private var bag: Set<AnyCancellable> = []
    init() {
        NotificationCenter.default.publisher(for: NSApplication.didChangeScreenParametersNotification)
            .merge(with: NSWorkspace.shared.notificationCenter.publisher(for: NSWorkspace.didWakeNotification), NSWorkspace.shared.notificationCenter.publisher(for: NSWorkspace.screensDidWakeNotification))
            // Plugging in one cable sends several notifications in a row.
            .debounce(for: .seconds(0.4), scheduler: DispatchQueue.main).sink { [weak self] _ in self?.changed.send() }.store(in: &bag)
    }
    var displays: [DisplayInfo] {
        NSScreen.screens.enumerated().compactMap { i, s in
            guard let id = (s.deviceDescription[NSDeviceDescriptionKey("NSScreenNumber")] as? NSNumber)?.uint32Value else { return nil }
            let uuid = CGDisplayCreateUUIDFromDisplayID(id).map { CFUUIDCreateString(nil, $0.takeRetainedValue()) as String }
            return DisplayInfo(id: id, uuid: uuid, name: s.localizedName, frame: s.frame, pixels: s.convertRectToBacking(s.frame).size, refresh: Double(s.maximumFramesPerSecond), isMain: i == 0)
        }
    }
}

extension OutputTarget {
    /// The connected display this output was assigned to. Identifiers can change after replugging, so the permanent one counts first and the name last.
    func display(in all: [DisplayInfo]) -> DisplayInfo? {
        guard case .display(let id, let name) = kind else { return nil }
        if let u = displayUUID { if let d = all.first(where: { $0.uuid == u }) { return d } }
        if let d = all.first(where: { $0.id == id && $0.name == name }) { return d }
        let same = all.filter { $0.name == name }
        return same.count == 1 ? same[0] : nil
    }
    mutating func assign(_ d: DisplayInfo) { kind = .display(id: d.id, name: d.name); displayUUID = d.uuid }
    var isNDI: Bool { if case .ndi = kind { true } else { false } }
    /// The background is left out and travels as a transparent part.
    var isSeeThrough: Bool { isNDI && (ndi?.alpha ?? .none) != .none }
}
