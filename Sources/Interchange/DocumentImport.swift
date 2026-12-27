import AppKit
import PDFKit
import Core
import ProFormat
import Render

public enum ImportError: LocalizedError, Equatable {
    case unreadable(String), locked(String), empty(String), unknownKind(String), tooLarge(String), oldOffice(String)
    public var errorDescription: String? {
        switch self {
        case .unreadable(let n): "“\(n)” is damaged or not what its name says."
        case .locked(let n): "“\(n)” is protected with a password. Save a copy without it and try again."
        case .empty(let n): "“\(n)” has nothing to import."
        case .unknownKind(let n): "“\(n)” is a kind of file Amvon cannot import."
        case .tooLarge(let n): "“\(n)” is too large to import."
        case .oldOffice(let n): "“\(n)” is in the old Office format. Save it as .docx or .pptx and try again."
        }
    }
}

/// Text of documents, reduced to paragraphs. Formatting is dropped on purpose: songs get their look from the theme.
public enum TextImport {
    static let extensions = ["txt", "text", "md", "rtf", "rtfd", "docx", "doc"]
    public static func text(of url: URL) throws -> String {
        let name = url.lastPathComponent
        let size = (try? url.resourceValues(forKeys: [.fileSizeKey]))?.fileSize ?? 0
        guard size < 200 << 20 else { throw ImportError.tooLarge(name) }
        let s: String
        switch url.pathExtension.lowercased() {
        case "docx": s = try docx(ZipReader(url: url), name: name)
        case "doc": throw ImportError.oldOffice(name)
        case "rtf": guard let a = NSAttributedString(rtf: try Data(contentsOf: url), documentAttributes: nil) else { throw ImportError.unreadable(name) }; s = a.string
        case "rtfd": guard let w = try? FileWrapper(url: url), let a = NSAttributedString(rtfdFileWrapper: w, documentAttributes: nil) else { throw ImportError.unreadable(name) }; s = a.string.replacingOccurrences(of: "\u{FFFC}", with: "")
        default: guard let t = TextFile.decode(try Data(contentsOf: url)) else { throw ImportError.unreadable(name) }; s = t
        }
        guard !s.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty else { throw ImportError.empty(name) }
        return s
    }
    /// Paragraphs become lines; empty paragraphs and page breaks become blank lines, which divide slides.
    static func docx(_ zip: ZipReader, name: String) throws -> String {
        try zip.checkPaths()
        guard zip.entry("word/document.xml") != nil else { throw ImportError.unreadable(name) }
        guard let body = try XMLNode.parse(zip.data("word/document.xml")).first("body") else { throw ImportError.unreadable(name) }
        var out = ""
        func runs(_ n: XMLNode) {
            for c in n.children {
                switch c.name {
                case "t": out += c.text
                case "tab": out += "\t"
                case "br": out += c["type"] == "page" ? "\n\n" : "\n"
                case "cr": out += "\n"
                case "noBreakHyphen": out += "-"
                case "p": block(c)
                case "pPr", "rPr", "del", "instrText", "footnoteReference", "Fallback", "delText": break
                default: runs(c)
                }
            }
        }
        func block(_ n: XMLNode) {
            switch n.name {
            case "p":
                if n.at("pPr", "pageBreakBefore") != nil { out += "\n" }
                runs(n); out += "\n"
            case "tbl": for row in n.all("tr") { for cell in row.all("tc") { cell.children.forEach(block) } }
            case "sdt": n.first("sdtContent")?.children.forEach(block)
            case "tcPr", "tblPr", "sectPr": break
            default: n.children.forEach(block)
            }
        }
        body.children.forEach(block)
        return out
    }
}

/// Pages of a PDF and picture files as slides. Pictures are written into the media folder of the workspace.
public enum PictureImport {
    static let extensions = ["jpg", "jpeg", "png", "heic", "heif", "tif", "tiff", "gif", "bmp", "webp"]
    static let maximumPages = 1000

    public static func pdf(_ url: URL, builder: DeckBuilder, mediaFolder: URL, isCancelled: () -> Bool = { false }, progress: (Progress) -> Void = { _ in }) throws -> ProPresentation {
        let name = url.lastPathComponent, title = url.deletingPathExtension().lastPathComponent
        guard let doc = PDFDocument(url: url) else { throw ImportError.unreadable(name) }
        guard !doc.isLocked else { throw ImportError.locked(name) }
        guard doc.pageCount > 0 else { throw ImportError.empty(name) }
        guard doc.pageCount <= maximumPages else { throw ImportError.tooLarge(name) }
        return try Staged.write(to: mediaFolder, named: FileName.safe(title)) { folder, final in
            var cues: [ProCue] = []
            for i in 0..<doc.pageCount {
                if isCancelled() { throw CancellationError() }
                progress(Progress("Drawing pages", i, doc.pageCount))
                try autoreleasepool {
                    guard let page = doc.page(at: i), let image = render(page, longest: 3840) else { throw ImportError.unreadable(name) }
                    let file = String(format: "%@ %03d.png", FileName.safe(title), i + 1)
                    guard let png = NSBitmapImageRep(cgImage: image).representation(using: .png, properties: [:]) else { throw ImportError.unreadable(name) }
                    try png.write(to: folder.appendingPathComponent(file))
                    let e = builder.picture(final.appendingPathComponent(file), pixels: ProSize(Double(image.width), Double(image.height)), name: "Page")
                    cues.append(builder.cue(elements: [e], background: .black, name: "", themed: false))
                }
            }
            return builder.presentation(title, sections: [("Pages", cues)])
        }
    }
    static func render(_ page: PDFPage, longest: Double) -> CGImage? {
        let b = page.bounds(for: .cropBox), turned = page.rotation % 180 != 0, w = turned ? b.height : b.width, h = turned ? b.width : b.height
        guard w > 0, h > 0, w.isFinite, h.isFinite else { return nil }
        let k = min(longest / max(w, h), 8), pw = max(1, Int(w * k)), ph = max(1, Int(h * k))
        guard let c = CGContext(data: nil, width: pw, height: ph, bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return nil }
        c.setFillColor(.white); c.fill(CGRect(x: 0, y: 0, width: pw, height: ph))
        c.scaleBy(x: k, y: k)
        page.draw(with: .cropBox, to: c)
        return c.makeImage()
    }
    /// One slide per picture, in the order given. Slides link to the pictures where they are, unless `copies` is on.
    public static func pictures(_ urls: [URL], title: String, builder: DeckBuilder, fills: Bool, mediaFolder: URL, copies: Bool = false, progress: (Progress) -> Void = { _ in }) throws -> (ProPresentation, skipped: [String]) {
        var skipped: [String] = []
        func deck(_ home: (URL) throws -> URL) throws -> ProPresentation {
            var cues: [ProCue] = []
            for (i, u) in urls.enumerated() {
                progress(Progress(copies ? "Copying pictures" : "Reading pictures", i, urls.count))
                guard let size = MediaSearch.pictureSize(u) else { skipped.append(u.lastPathComponent); continue }
                cues.append(builder.cue(elements: [builder.picture(try home(u), pixels: size, fills: fills)], background: .black, name: u.deletingPathExtension().lastPathComponent, themed: false))
            }
            guard !cues.isEmpty else { throw ImportError.unreadable(urls.first?.lastPathComponent ?? title) }
            return builder.presentation(title, sections: [("Pictures", cues)])
        }
        guard copies else { return (try deck { Workspace.isPassing($0) ? try Workspace.copy($0, into: mediaFolder) : $0.standardizedFileURL }, skipped) }
        let p = try Staged.write(to: mediaFolder, named: FileName.safe(title)) { folder, final in
            try deck { u in
                let t = FileName.free(folder, u.deletingPathExtension().lastPathComponent, u.pathExtension)
                try FileManager.default.copyItem(at: u, to: t)
                return final.appendingPathComponent(t.lastPathComponent)
            }
        }
        return (p, skipped)
    }
}
/// Files are collected in a hidden folder and appear under their final name only when all of them are ready.
enum Staged {
    static func write<T>(to parent: URL, named name: String, _ body: (_ folder: URL, _ final: URL) throws -> T) throws -> T {
        let fm = FileManager.default, part = parent.appendingPathComponent(".amvon-\(UUID().uuidString)")
        let final = FileName.free(parent, name, "")
        try fm.createDirectory(at: part, withIntermediateDirectories: true)
        do {
            let r = try body(part, final)
            if try fm.contentsOfDirectory(atPath: part.path).isEmpty { try fm.removeItem(at: part) } else { try fm.moveItem(at: part, to: final) }
            return r
        } catch { try? fm.removeItem(at: part); throw error }
    }
}
