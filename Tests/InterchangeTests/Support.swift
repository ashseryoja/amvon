import AppKit
import Testing
import Core
import ProFormat
import Render
@testable import Interchange

enum Tree {
    /// Path, size, date and content of every file, to prove that a folder was not touched.
    static func fingerprint(_ root: URL) throws -> [String: String] {
        var out: [String: String] = [:]
        for case let u as URL in FileManager.default.enumerator(at: root, includingPropertiesForKeys: [.isRegularFileKey, .fileSizeKey, .contentModificationDateKey])! {
            let v = try u.resourceValues(forKeys: [.isRegularFileKey, .fileSizeKey, .contentModificationDateKey])
            guard v.isRegularFile == true else { continue }
            out[u.path] = "\(v.fileSize ?? 0) \(v.contentModificationDate?.timeIntervalSince1970 ?? 0) \(try Data(contentsOf: u).hashValue)"
        }
        return out
    }
}
/// A folder that disappears with the test.
final class Scratch {
    let url: URL
    init() throws { url = FileManager.default.temporaryDirectory.appendingPathComponent("amvon-test-\(UUID())").standardizedFileURL; try FileManager.default.createDirectory(at: url, withIntermediateDirectories: true) }
    deinit { try? FileManager.default.removeItem(at: url) }
    func callAsFunction(_ name: String) -> URL { url.appendingPathComponent(name) }
    @discardableResult func write(_ name: String, _ data: Data) throws -> URL { let u = self(name); try FileManager.default.createDirectory(at: u.deletingLastPathComponent(), withIntermediateDirectories: true); try data.write(to: u); return u }
    @discardableResult func write(_ name: String, _ text: String) throws -> URL { try write(name, Data(text.utf8)) }
    @discardableResult func picture(_ name: String, _ w: Int = 64, _ h: Int = 36, _ color: NSColor = .systemTeal) throws -> URL { try write(name, Self.png(w, h, color)) }
    static func png(_ w: Int, _ h: Int, _ color: NSColor = .systemTeal) -> Data {
        let r = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: w, pixelsHigh: h, bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
        NSGraphicsContext.saveGraphicsState(); NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: r); color.setFill(); NSRect(x: 0, y: 0, width: w, height: h).fill(); NSGraphicsContext.restoreGraphicsState()
        return r.representation(using: .png, properties: [:])!
    }
    @MainActor func context(_ name: String = "Workspace") -> AppContext { AppContext(workspace: Workspace(root: self(name))) }
}
func texts(_ p: ProPresentation) -> [[String]] { p.sequence().map { $0.cue.slide!.elements.filter { $0.rtf != nil }.map(Plain.text) } }
func raw(_ build: (inout WireMessage) -> Void) -> WireMessage { var m = WireMessage(); build(&m); return m }
func uuidMessage(_ s: String) -> WireMessage { raw { $0.set(1, string: s) } }
