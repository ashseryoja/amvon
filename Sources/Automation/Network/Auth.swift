import Foundation
import CryptoKit
import CommonCrypto
import Core

public enum Role: String, Codable, CaseIterable, Sendable { case view, control }

/// A password as it is kept on disk: salted and slow to guess, never the password itself.
struct StoredSecret: Codable, Equatable, Sendable {
    var salt: Data, hash: Data, iterations: Int, isCode: Bool
    init(_ password: String, isCode: Bool, iterations: Int = 210_000) {
        salt = Data((0..<16).map { _ in UInt8.random(in: .min ... .max) }); self.iterations = iterations; self.isCode = isCode
        hash = Data()
        hash = derive(password)
    }
    private func derive(_ password: String) -> Data {
        // Codes are read aloud and typed on phones, so case, spaces and dashes do not matter in them.
        let p = isCode ? password.uppercased().filter { $0.isLetter || $0.isNumber } : password
        var out = Data(count: 32)
        let bytes = Array(p.utf8).map { CChar(bitPattern: $0) }
        let r = out.withUnsafeMutableBytes { o in salt.withUnsafeBytes { s in
            CCKeyDerivationPBKDF(CCPBKDFAlgorithm(kCCPBKDF2), bytes, bytes.count, s.bindMemory(to: UInt8.self).baseAddress, salt.count, CCPseudoRandomAlgorithm(kCCPRFHmacAlgSHA256), UInt32(iterations), o.bindMemory(to: UInt8.self).baseAddress, 32)
        } }
        precondition(r == kCCSuccess, "key derivation failed")
        return out
    }
    func matches(_ password: String) -> Bool { constantTimeEqual(derive(password), hash) }

    static func newCode() -> String {
        let set = Array("ABCDEFGHJKMNPQRSTUVWXYZ23456789") // without look-alikes
        let c = (0..<8).map { _ in set.randomElement()! }
        return String(c[0..<4]) + "-" + String(c[4..<8])
    }
}
/// Takes the same time wherever the first difference is.
func constantTimeEqual(_ a: Data, _ b: Data) -> Bool {
    guard a.count == b.count else { return false }
    return zip(a, b).reduce(UInt8(0)) { $0 | ($1.0 ^ $1.1) } == 0
}

/// A phone, computer or controller that has signed in. Only a hash of its key is kept.
struct PairedDevice: Codable, Equatable, Identifiable, Sendable {
    var id = UUID(); var name: String; var role: Role; var keyHash: Data; var created = Date(); var lastSeen = Date()
}

/// What is saved about network access.
struct AccessRecord: Codable, Equatable, Sendable {
    var control: StoredSecret?, view: StoredSecret?, devices: [PairedDevice] = []
}

/// Checks passwords and keys. Used from the server's queues, so everything is behind one lock.
final class Auth: @unchecked Sendable {
    enum LoginError: Error, Equatable { case wrong, wait(seconds: Int), notSet }
    static let lifetime: TimeInterval = 30 * 86400, freeAttempts = 5, globalAttempts = 60, maxDevices = 60
    private struct Failures { var count = 0; var until = Date.distantPast; var last = Date.distantPast }
    private let lock = NSLock()
    private var record: AccessRecord
    private var failures: [String: Failures] = [:], global = Failures()
    private let now: @Sendable () -> Date
    /// Called on any thread after a change that has to be saved.
    var changed: (@Sendable (AccessRecord) -> Void)?
    /// Called with the devices that lost access.
    var revoked: (@Sendable (Set<UUID>) -> Void)?

    init(_ r: AccessRecord, now: @escaping @Sendable () -> Date = { Date() }) { record = r; self.now = now }
    private func locked<T>(_ f: () -> T) -> T { lock.lock(); defer { lock.unlock() }; return f() }
    var snapshot: AccessRecord { locked { record } }
    var isReady: Bool { locked { record.control != nil } }

    func set(_ s: StoredSecret?, for role: Role) {
        let r = locked { if role == .control { record.control = s } else { record.view = s }; return record }
        changed?(r)
    }
    /// Slow on purpose. Do not call it on the main thread or on the server's queue.
    func login(_ password: String, name: String, client: String) -> Result<(key: String, device: PairedDevice), LoginError> {
        let t = now()
        let (wait, control, view): (Int, StoredSecret?, StoredSecret?) = locked {
            let until = max(failures[client]?.until ?? .distantPast, global.until)
            // Count the attempt before checking it, so parallel guesses cannot slip past the limit.
            if until <= t { fail(client, t) }
            return (until > t ? Int(until.timeIntervalSince(t).rounded(.up)) : 0, record.control, record.view)
        }
        if wait > 0 { return .failure(.wait(seconds: wait)) }
        guard control != nil || view != nil else { return .failure(.notSet) }
        // Both are always checked, so timing does not tell which one exists or matched.
        let isControl = control?.matches(password) ?? false, isView = view?.matches(password) ?? false
        guard isControl || isView else { return .failure(.wrong) }
        locked { failures[client] = nil; global.count = max(0, global.count - 1) }
        return .success(issue(isControl ? .control : .view, name: name))
    }
    /// Must be called with the lock held.
    private func fail(_ client: String, _ t: Date) {
        func count(_ f: inout Failures, free: Int) {
            if t.timeIntervalSince(f.last) > 900 { f.count = 0 }
            f.count += 1; f.last = t
            if f.count >= free { f.until = t.addingTimeInterval(min(900, 30 * pow(2, Double(f.count - free)))) }
        }
        if failures.count > 500 { failures = failures.filter { t.timeIntervalSince($0.value.last) < 900 } }
        count(&failures[client, default: Failures()], free: Self.freeAttempts)
        count(&global, free: Self.globalAttempts)
    }
    /// Makes a key for a device. The key is returned once and cannot be read later.
    func issue(_ role: Role, name: String) -> (key: String, device: PairedDevice) {
        let key = Data((0..<32).map { _ in UInt8.random(in: .min ... .max) }).base64URL
        let d = PairedDevice(name: String(name.filter { !$0.isNewline }.prefix(60)), role: role, keyHash: Self.hash(key), created: now(), lastSeen: now())
        let r = locked {
            record.devices.append(d)
            if record.devices.count > Self.maxDevices { record.devices.sort { $0.lastSeen < $1.lastSeen }; record.devices.removeFirst(record.devices.count - Self.maxDevices) }
            return record
        }
        changed?(r)
        return (key, d)
    }
    func device(for key: String) -> PairedDevice? {
        guard key.utf8.count == 43 else { return nil }
        let h = Self.hash(key), t = now()
        var save: AccessRecord?
        let found: PairedDevice? = locked {
            var hit: Int?
            for (i, d) in record.devices.enumerated() where constantTimeEqual(d.keyHash, h) { hit = i }
            guard let i = hit, t.timeIntervalSince(record.devices[i].lastSeen) < Self.lifetime else { return nil }
            if t.timeIntervalSince(record.devices[i].lastSeen) > 3600 { record.devices[i].lastSeen = t; save = record }
            return record.devices[i]
        }
        if let save { changed?(save) }
        return found
    }
    func revoke(_ ids: Set<UUID>) {
        let r = locked { record.devices.removeAll { ids.contains($0.id) }; return record }
        changed?(r); revoked?(ids)
    }
    private static func hash(_ key: String) -> Data { Data(SHA256.hash(data: Data(key.utf8))) }
}

extension Data {
    var base64URL: String { base64EncodedString().replacingOccurrences(of: "+", with: "-").replacingOccurrences(of: "/", with: "_").replacingOccurrences(of: "=", with: "") }
}
