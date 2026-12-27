import Foundation
import Network

struct OSCSettings: Codable, Equatable, Sendable {
    var isOn = false, port: UInt16 = 8421, interface = "lo0"
    /// Addresses that may send. Nobody else is heard; there is no password in this protocol.
    var allowed: [String] = ["127.0.0.1"]
}

/// Receives datagrams on one chosen network and passes on those from the allowed addresses.
@MainActor final class OSCService: ObservableObject {
    enum State: Equatable { case off, on(address: String, port: UInt16), failed(String) }
    @Published private(set) var state = State.off
    @Published private(set) var last: (text: String, accepted: Bool)?
    var receive: (OSCMessage) -> Void = { _ in }
    private var socket: OSCSocket?

    func apply(_ s: OSCSettings, interfaces: [NetworkInterface] = NetworkInterface.all()) {
        socket?.close(); socket = nil
        guard s.isOn else { state = .off; return }
        guard let i = interfaces.first(where: { $0.name == s.interface }) else { state = .failed("The chosen network is not connected now."); return }
        do {
            let new = try OSCSocket(address: i.address, port: s.port, allowed: Set(s.allowed)) { [weak self] from, messages in
                DispatchQueue.main.async { MainActor.assumeIsolated {
                    guard let self, self.socket != nil else { return }
                    guard let messages else { self.last = ("Ignored a message from \(from)", false); return }
                    for m in messages { self.last = ("\(m.address) from \(from)", true); self.receive(m) }
                } }
            }
            socket = new; state = .on(address: i.address, port: new.port)
        } catch { state = .failed((error as? POSIXError)?.code == .EADDRINUSE ? "Port \(s.port) is already used by another program. Choose another port." : "Could not listen on port \(s.port).") }
    }
    func stop() { socket?.close(); socket = nil; state = .off }
}

/// A plain UDP socket: one address, no connections to keep, and the sender's address is known before anything is read from the packet.
private final class OSCSocket: @unchecked Sendable {
    private let source: DispatchSourceRead
    let port: UInt16
    /// `receive` gets nil instead of messages when the sender is not allowed or the packet makes no sense.
    init(address: String, port: UInt16, allowed: Set<String>, receive: @escaping @Sendable (String, [OSCMessage]?) -> Void) throws {
        let fd = Darwin.socket(AF_INET, SOCK_DGRAM, 0)
        guard fd >= 0 else { throw POSIXError(.EIO) }
        var a = sockaddr_in(); a.sin_family = sa_family_t(AF_INET); a.sin_len = UInt8(MemoryLayout<sockaddr_in>.size); a.sin_port = port.bigEndian; inet_pton(AF_INET, address, &a.sin_addr)
        var size = socklen_t(MemoryLayout<sockaddr_in>.size)
        let r = withUnsafeMutablePointer(to: &a) { $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { bind(fd, $0, size) == 0 && getsockname(fd, $0, &size) == 0 } }
        guard r, fcntl(fd, F_SETFL, O_NONBLOCK) == 0 else { let e = errno; Darwin.close(fd); throw POSIXError(POSIXErrorCode(rawValue: e) ?? .EIO) }
        self.port = UInt16(bigEndian: a.sin_port)
        source = DispatchSource.makeReadSource(fileDescriptor: fd, queue: DispatchQueue(label: "amvon.osc", qos: .userInitiated))
        source.setEventHandler {
            var buffer = [UInt8](repeating: 0, count: OSCMessage.maxPacket + 1)
            for _ in 0..<64 {
                var from = sockaddr_in(), length = socklen_t(MemoryLayout<sockaddr_in>.size)
                let n = withUnsafeMutablePointer(to: &from) { $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { recvfrom(fd, &buffer, buffer.count, 0, $0, &length) } }
                guard n >= 0 else { return }
                var text = [CChar](repeating: 0, count: Int(INET_ADDRSTRLEN)); inet_ntop(AF_INET, &from.sin_addr, &text, socklen_t(text.count))
                let sender = String(cString: text)
                receive(sender, allowed.contains(sender) ? OSCMessage.parse(Data(buffer[0..<n])) : nil)
            }
        }
        source.setCancelHandler { Darwin.close(fd) }
        source.resume()
    }
    func close() { source.cancel() }
}
