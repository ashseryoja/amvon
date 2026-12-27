import Foundation
import SystemConfiguration

/// A network connection of this Mac that a service can be bound to.
struct NetworkInterface: Hashable, Identifiable, Sendable {
    var name: String, title: String, address: String
    var id: String { name }
    var isLocal: Bool { name == "lo0" }

    /// This Mac's IPv4 interfaces that are up, loopback included.
    static func all() -> [NetworkInterface] {
        var first: UnsafeMutablePointer<ifaddrs>?
        guard getifaddrs(&first) == 0 else { return [] }
        defer { freeifaddrs(first) }
        var titles: [String: String] = ["lo0": "This Mac only"]
        for i in (SCNetworkInterfaceCopyAll() as? [SCNetworkInterface]) ?? [] {
            if let b = SCNetworkInterfaceGetBSDName(i) as String?, let t = SCNetworkInterfaceGetLocalizedDisplayName(i) as String? { titles[b] = t }
        }
        var list: [NetworkInterface] = []
        for p in sequence(first: first, next: { $0?.pointee.ifa_next }).compactMap({ $0 }) {
            guard let a = p.pointee.ifa_addr, a.pointee.sa_family == UInt8(AF_INET), p.pointee.ifa_flags & UInt32(IFF_UP) != 0 else { continue }
            var host = [CChar](repeating: 0, count: Int(NI_MAXHOST))
            guard getnameinfo(a, socklen_t(a.pointee.sa_len), &host, socklen_t(host.count), nil, 0, NI_NUMERICHOST) == 0 else { continue }
            let name = String(cString: p.pointee.ifa_name)
            guard !list.contains(where: { $0.name == name }) else { continue }
            list.append(NetworkInterface(name: name, title: titles[name] ?? name, address: String(cString: host)))
        }
        return list.sorted { ($0.isLocal ? 1 : 0, $0.name) < ($1.isLocal ? 1 : 0, $1.name) }
    }
    /// Name other devices on the network can use, such as `studio.local`.
    static var localName: String? { (SCDynamicStoreCopyLocalHostName(nil) as String?).map { $0.lowercased() + ".local" } }
}

func isAddress(_ s: String) -> Bool {
    var a = in_addr(), b = in6_addr()
    return inet_pton(AF_INET, s, &a) == 1 || inet_pton(AF_INET6, s, &b) == 1
}
