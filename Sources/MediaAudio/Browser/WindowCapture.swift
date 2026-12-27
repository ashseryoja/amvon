import AppKit
import ScreenCaptureKit

/// Films a window of this app. macOS lets a program do that with its own windows without asking for the screen.
/// Web pages draw their pictures and videos in processes of their own, so this is the only way to get them onto several outputs at once.
@available(macOS 14.4, *) final class WindowCapture: NSObject, SCStreamOutput, SCStreamDelegate, @unchecked Sendable {
    private let queue = DispatchQueue(label: "amvon.browser.film", qos: .userInteractive), onFrame: @Sendable (CVPixelBuffer) -> Void, onStop: @Sendable (Error) -> Void
    private var stream: SCStream?
    init(onFrame: @escaping @Sendable (CVPixelBuffer) -> Void, onStop: @escaping @Sendable (Error) -> Void) { self.onFrame = onFrame; self.onStop = onStop }

    /// `area` in points from the top left corner of the window; nil films all of it.
    @MainActor func start(_ window: NSWindow, area: CGRect?, pixels: CGSize) async throws {
        let number = CGWindowID(window.windowNumber)
        guard let w = try await SCShareableContent.currentProcess.windows.first(where: { $0.windowID == number }) else { throw CocoaError(.featureUnsupported) }
        let c = SCStreamConfiguration()
        c.width = Int(pixels.width / 2) * 2; c.height = Int(pixels.height / 2) * 2
        if let area { c.sourceRect = area }
        c.minimumFrameInterval = CMTime(value: 1, timescale: 60); c.pixelFormat = kCVPixelFormatType_32BGRA; c.colorSpaceName = CGColorSpace.sRGB
        c.showsCursor = false; c.ignoreShadowsSingleWindow = true; c.shouldBeOpaque = true; c.captureResolution = .best
        // The outputs hold on to the last six frames.
        c.queueDepth = 8
        let s = SCStream(filter: SCContentFilter(desktopIndependentWindow: w), configuration: c, delegate: self)
        try s.addStreamOutput(self, type: .screen, sampleHandlerQueue: queue)
        stream = s
        try await s.startCapture()
    }
    func stop() { let s = stream; stream = nil; Task { try? await s?.stopCapture() } }
    func stream(_ s: SCStream, didOutputSampleBuffer b: CMSampleBuffer, of t: SCStreamOutputType) {
        // Without a change on the page there is no new picture, only a note that time went by.
        guard let a = CMSampleBufferGetSampleAttachmentsArray(b, createIfNecessary: false) as? [[SCStreamFrameInfo: Any]], a.first?[.status] as? Int == SCFrameStatus.complete.rawValue, let i = b.imageBuffer else { return }
        onFrame(i)
    }
    func stream(_ s: SCStream, didStopWithError e: Error) { if stream != nil { onStop(e) } }
}
