import AppKit
import AVFoundation
import ProFormat
import SwiftUI
import Testing
@testable import Core
@testable import Render

/// Pictures and stills of files that move, are replaced or begin later.
@Suite(.serialized) @MainActor struct PictureFiles {
    let folder: URL
    init() throws { folder = FileManager.default.temporaryDirectory.appending(path: "amvon-pictures-" + UUID().uuidString); try FileManager.default.createDirectory(at: folder.appending(path: "Media"), withIntermediateDirectories: true) }
    private func plain(_ c: NSColor, _ size: Int = 32) -> CGImage {
        let g = CGContext(data: nil, width: size, height: size, bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!
        g.setFillColor(c.cgColor); g.fill(CGRect(x: 0, y: 0, width: size, height: size)); return g.makeImage()!
    }
    /// An uncompressed picture, so that two of them have the same number of bytes.
    private func write(_ c: NSColor, _ name: String) throws -> URL { let u = folder.appending(path: name); try NSBitmapImageRep(cgImage: plain(c)).representation(using: .bmp, properties: [:])!.write(to: u); return u }
    /// "red", "green" or "blue", whichever is strongest in the middle.
    private func color(_ i: CGImage?) -> String? {
        guard let i, let c = NSBitmapImageRep(cgImage: i).colorAt(x: i.width / 2, y: i.height / 2)?.usingColorSpace(.sRGB) else { return nil }
        return max(c.redComponent, c.greenComponent, c.blueComponent) < 0.2 ? "dark" : [("red", c.redComponent), ("green", c.greenComponent), ("blue", c.blueComponent)].max { $0.1 < $1.1 }!.0
    }
    private func slide(_ m: ProMedia) -> ProSlide {
        var e = ProElement(name: "P", frame: ProRect(0, 0, 1920, 1080)); e.fillEnabled = true; e.fillMedia = m; var s = ProSlide(size: ProSize(1920, 1080)); s.elements = [e]; return s
    }

    /// As when a new version is copied over the old one with its date kept: only the number of the file differs.
    @Test func aReplacedPictureShowsItsNewContent() throws {
        let u = try write(.red, "a.bmp"), date = Date(timeIntervalSince1970: 1_700_000_000), cache = ImageCache(pixels: 64, megabytes: 4), m = ProMedia(url: u, content: .image)
        func job() -> PartJob { PartJob(part: SlidePlan(slide(m)).parts[0], slide: slide(m), canvas: CGSize(width: 1920, height: 1080), scale: 0.05, live: LiveContent(), files: [u: u]) }
        try FileManager.default.setAttributes([.modificationDate: date], ofItemAtPath: u.path); let old = FileStamp(u)
        #expect(color(cache.image(u)) == "red"); #expect(color(job().draw()?.image) == "red"); #expect(cache.image(u) === cache.image(u))
        let n = try write(.blue, "b.bmp"); try FileManager.default.setAttributes([.modificationDate: date], ofItemAtPath: n.path); _ = try FileManager.default.replaceItemAt(u, withItemAt: n, options: .usingNewMetadataOnly)
        #expect(FileStamp(u) != old); #expect(color(cache.image(u)) == "blue"); #expect(color(job().draw()?.image) == "blue")
        try FileManager.default.removeItem(at: u); #expect(cache.image(u) == nil)
    }
    /// The first two seconds are red and cut off, the rest is blue.
    @Test func aStillOfAVideoComesFromAfterItsStart() async throws {
        let u = folder.appending(path: "v.mov"), w = try AVAssetWriter(outputURL: u, fileType: .mov)
        let i = AVAssetWriterInput(mediaType: .video, outputSettings: [AVVideoCodecKey: AVVideoCodecType.h264, AVVideoWidthKey: 128, AVVideoHeightKey: 128, AVVideoCompressionPropertiesKey: [AVVideoMaxKeyFrameIntervalKey: 1000]])
        let a = AVAssetWriterInputPixelBufferAdaptor(assetWriterInput: i, sourcePixelBufferAttributes: [kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32BGRA, kCVPixelBufferWidthKey as String: 128, kCVPixelBufferHeightKey as String: 128])
        w.add(i); #expect(w.startWriting()); w.startSession(atSourceTime: .zero)
        for f in 0..<40 {
            var b: CVPixelBuffer?; CVPixelBufferCreate(nil, 128, 128, kCVPixelFormatType_32BGRA, [kCVPixelBufferIOSurfacePropertiesKey: [:]] as CFDictionary, &b); let p = try #require(b); CVPixelBufferLockBaseAddress(p, [])
            let g = CGContext(data: CVPixelBufferGetBaseAddress(p), width: 128, height: 128, bitsPerComponent: 8, bytesPerRow: CVPixelBufferGetBytesPerRow(p), space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)!
            g.setFillColor((f < 20 ? NSColor.red : .blue).cgColor); g.fill(CGRect(x: 0, y: 0, width: 128, height: 128)); CVPixelBufferUnlockBaseAddress(p, [])
            while !i.isReadyForMoreMediaData { try await Task.sleep(for: .milliseconds(5)) }
            #expect(a.append(p, withPresentationTime: CMTime(value: CMTimeValue(f), timescale: 10)))
        }
        i.markAsFinished(); await w.finishWriting(); #expect(w.status == .completed)
        var m = ProMedia(url: u, content: .video); #expect(m.start == 0); m.raw.edit([6, 3]) { $0.set(2, double: 2) }; #expect(m.start == 2)
        let cache = ImageCache(pixels: 64, megabytes: 4); #expect(color(cache.image(u)) == "red"); #expect(color(cache.image(u, from: 2)) == "blue"); #expect(color(cache.image(u, from: 3.8)) == "blue")
        #expect(color(SlideRenderer().image(slide(m), pixels: CGSize(width: 64, height: 36))) == "blue")
    }
    /// The slide names a place on another Mac; the file lies in the media folder of the workspace.
    @Test func smallPicturesFindMediaInTheWorkspace() async throws {
        _ = try write(.green, "Media/moved.bmp"); let m = ProMedia(url: URL(fileURLWithPath: "/Volumes/Elsewhere/moved.bmp"), content: .image), find = MediaFinder(folder: folder.appending(path: "Media"))
        #expect(find(m.url)?.path == folder.appending(path: "Media/moved.bmp").path); #expect(MediaFinder()(m.url) == nil); #expect(find(URL(string: "https://example.com/a.png")) != nil)
        func shown(_ f: MediaFinder) async -> String? {
            let h = NSHostingView(rootView: SlideThumbnail(slide(m), width: 64).environment(\.mediaFinder, f)); h.frame = CGRect(x: 0, y: 0, width: 64, height: 36)
            for _ in 0..<40 { // it is drawn in the background
                h.layoutSubtreeIfNeeded(); let r = h.bitmapImageRepForCachingDisplay(in: h.bounds)!; h.cacheDisplay(in: h.bounds, to: r); let c = color(r.cgImage)
                if c != "dark" { return c }; try? await Task.sleep(for: .milliseconds(25))
            }
            return "dark"
        }
        #expect(await shown(find) == "green"); #expect(await shown(MediaFinder()) != "green")
    }
}
