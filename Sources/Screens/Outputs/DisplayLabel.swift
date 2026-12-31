import AppKit

/// The card shown while identifying displays.
final class DisplayLabel: NSView {
    private let text: NSAttributedString
    init(number: Int, name: String, detail: String) {
        let p = NSMutableParagraphStyle(); p.alignment = .center
        let t = NSMutableAttributedString(string: "\(number)\n", attributes: [.font: NSFont.systemFont(ofSize: 96, weight: .semibold), .foregroundColor: NSColor.white, .paragraphStyle: p])
        t.append(NSAttributedString(string: "\(name)\n", attributes: [.font: NSFont.systemFont(ofSize: 17, weight: .medium), .foregroundColor: NSColor.white, .paragraphStyle: p]))
        t.append(NSAttributedString(string: detail, attributes: [.font: NSFont.systemFont(ofSize: 13), .foregroundColor: NSColor(white: 0.7, alpha: 1), .paragraphStyle: p]))
        text = t
        super.init(frame: CGRect(x: 0, y: 0, width: 340, height: 210))
    }
    required init?(coder: NSCoder) { fatalError("not used") }
    override func draw(_ r: NSRect) {
        NSColor(white: 0.05, alpha: 0.94).setFill(); NSBezierPath(roundedRect: bounds, xRadius: 20, yRadius: 20).fill()
        let h = text.boundingRect(with: bounds.size, options: .usesLineFragmentOrigin).height
        text.draw(in: CGRect(x: 0, y: (bounds.height - h) / 2, width: bounds.width, height: h))
    }
}
