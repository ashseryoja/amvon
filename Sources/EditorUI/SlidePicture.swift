import Core
import ProFormat
import Render
import SwiftUI

/// A small picture of a slide, drawn in the background and kept until the slide changes. Finds media that moved into the workspace.
struct SlidePicture: View {
    let slide: ProSlide, width: Double, media: URL
    @State private var image: CGImage?
    private struct Key: Equatable { let raw: WireMessage, width: Double }
    var body: some View {
        ZStack { DS.bg; if let image { Image(decorative: image, scale: 2).resizable() } }.aspectRatio(slide.size.width / max(slide.size.height, 1), contentMode: .fit)
            .task(id: Key(raw: slide.raw, width: width)) {
                let s = slide, w = max(20, width) * 2, folder = media
                if image != nil { try? await Task.sleep(for: .milliseconds(120)) } // not at every step of a drag
                guard !Task.isCancelled else { return }
                let r = await Task.detached(priority: .userInitiated) { () -> CGImage? in
                    var d = SlideRenderer(); d.image = { ImageCache.shared.image(find($0.url, in: folder)) }
                    return d.image(s, pixels: CGSize(width: w, height: w * s.size.height / max(s.size.width, 1)))
                }.value
                if !Task.isCancelled { image = r }
            }
    }
}
private func find(_ url: URL?, in folder: URL) -> URL? {
    guard let url else { return nil }; if !url.isFileURL || FileManager.default.fileExists(atPath: url.path) { return url }
    let local = folder.appendingPathComponent(url.lastPathComponent); return FileManager.default.fileExists(atPath: local.path) ? local : nil
}
