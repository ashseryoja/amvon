import AppKit
import PDFKit
import Core
import ProFormat
import Render
import Testing
@testable import Interchange

/// A small PowerPoint file with neutral content.
enum Deck {
    static let ns = "xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\""
    static func rels(_ r: [(id: String, type: String, target: String)]) -> Data { Data(("<?xml version=\"1.0\"?><Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">" + r.map { "<Relationship Id=\"\($0.id)\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/\($0.type)\" Target=\"\($0.target)\"/>" }.joined() + "</Relationships>").utf8) }
    static func xml(_ tag: String, _ body: String, _ attributes: String = "") -> Data { Data("<?xml version=\"1.0\" encoding=\"UTF-8\"?><p:\(tag) \(ns) \(attributes)>\(body)</p:\(tag)>".utf8) }
    static func box(_ name: String, _ x: Int, _ y: Int, _ w: Int, _ h: Int, _ text: String, ph: String = "", props: String = "", body: String = "<a:bodyPr/>", geometry: String = "rect") -> String {
        "<p:sp><p:nvSpPr><p:cNvPr id=\"2\" name=\"\(name)\"/><p:cNvSpPr/><p:nvPr>\(ph)</p:nvPr></p:nvSpPr><p:spPr>" + (w > 0 ? "<a:xfrm><a:off x=\"\(x)\" y=\"\(y)\"/><a:ext cx=\"\(w)\" cy=\"\(h)\"/></a:xfrm>" : "") + "<a:prstGeom prst=\"\(geometry)\"/>\(props)</p:spPr>" + (text.isEmpty ? "" : "<p:txBody>\(body)\(text)</p:txBody>") + "</p:sp>"
    }
    static func par(_ t: String, _ run: String = "", _ props: String = "") -> String { "<a:p>\(props)<a:r><a:rPr \(run)</a:rPr><a:t>\(t)</a:t></a:r></a:p>" }
    static func pic(_ id: String, _ x: Int, _ y: Int, _ w: Int, _ h: Int) -> String { "<p:pic><p:nvPicPr><p:cNvPr id=\"5\" name=\"Photo\"/><p:cNvPicPr/><p:nvPr/></p:nvPicPr><p:blipFill><a:blip r:embed=\"\(id)\"/></p:blipFill><p:spPr><a:xfrm><a:off x=\"\(x)\" y=\"\(y)\"/><a:ext cx=\"\(w)\" cy=\"\(h)\"/></a:xfrm></p:spPr></p:pic>" }
    static func write(_ s: Scratch, _ name: String = "Talk.pptx", change: (inout [(String, Data)]) -> Void = { _ in }) throws -> URL {
        let theme = "<?xml version=\"1.0\"?><a:theme \(ns)><a:themeElements><a:clrScheme name=\"x\"><a:dk1><a:sysClr val=\"windowText\" lastClr=\"111111\"/></a:dk1><a:lt1><a:srgbClr val=\"FFFFFF\"/></a:lt1><a:accent1><a:srgbClr val=\"336699\"/></a:accent1></a:clrScheme><a:fontScheme name=\"x\"><a:majorFont><a:latin typeface=\"Georgia\"/></a:majorFont><a:minorFont><a:latin typeface=\"Helvetica Neue\"/></a:minorFont></a:fontScheme></a:themeElements></a:theme>"
        let title = par("Quarterly walk", "b=\"1\">") + "<a:p><a:r><a:t>in the park</a:t></a:r></a:p>"
        let group = "<p:grpSp><p:nvGrpSpPr><p:cNvPr id=\"9\" name=\"G\"/></p:nvGrpSpPr><p:grpSpPr><a:xfrm><a:off x=\"2000000\" y=\"1000000\"/><a:ext cx=\"4000000\" cy=\"2000000\"/><a:chOff x=\"0\" y=\"0\"/><a:chExt cx=\"2000000\" cy=\"1000000\"/></a:xfrm></p:grpSpPr>" + box("Inner", 1_000_000, 0, 1_000_000, 500_000, "", props: "<a:solidFill><a:srgbClr val=\"FF0000\"/></a:solidFill>", geometry: "ellipse") + "</p:grpSp>"
        var files: [(String, Data)] = [
            ("ppt/presentation.xml", xml("presentation", "<p:sldIdLst><p:sldId id=\"256\" r:id=\"rId2\"/><p:sldId id=\"257\" r:id=\"rId3\"/></p:sldIdLst><p:sldSz cx=\"12192000\" cy=\"6858000\"/>")),
            ("ppt/_rels/presentation.xml.rels", rels([("rId2", "slide", "slides/slide1.xml"), ("rId3", "slide", "/ppt/slides/slide2.xml")])),
            ("ppt/slides/slide1.xml", xml("sld", "<p:cSld><p:spTree>" + box("Title 1", 0, 0, 0, 0, title, ph: "<p:ph type=\"title\"/>") + pic("rId5", 6_096_000, 3_429_000, 3_048_000, 1_714_500) + group + box("Date", 0, 0, 100, 100, par("today", ">"), ph: "<p:ph type=\"dt\"/>") + "</p:spTree></p:cSld>")),
            ("ppt/slides/_rels/slide1.xml.rels", rels([("rId1", "slideLayout", "../slideLayouts/slideLayout1.xml"), ("rId5", "image", "../media/image1.png"), ("rId6", "notesSlide", "../notesSlides/notesSlide1.xml")])),
            ("ppt/slides/slide2.xml", xml("sld", "<p:cSld><p:bg><p:bgPr><a:solidFill><a:schemeClr val=\"accent1\"/></a:solidFill></p:bgPr></p:bg><p:spTree>" + box("Body", 1_219_200, 685_800, 6_096_000, 3_429_000, "<a:p><a:pPr lvl=\"0\"><a:buChar char=\"•\"/></a:pPr><a:r><a:rPr sz=\"2000\"><a:solidFill><a:srgbClr val=\"00FF00\"/></a:solidFill></a:rPr><a:t>Bring water</a:t></a:r></a:p>") + "<p:graphicFrame><p:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"9\" cy=\"9\"/></p:xfrm><a:graphic><a:graphicData uri=\"http://schemas.openxmlformats.org/drawingml/2006/chart\"/></a:graphic></p:graphicFrame></p:spTree></p:cSld>", "show=\"0\"")),
            ("ppt/slides/_rels/slide2.xml.rels", rels([("rId1", "slideLayout", "../slideLayouts/slideLayout1.xml")])),
            ("ppt/slideLayouts/slideLayout1.xml", xml("sldLayout", "<p:cSld><p:spTree>" + box("Title", 609_600, 342_900, 10_972_800, 1_371_600, "", ph: "<p:ph type=\"title\"/>") + "</p:spTree></p:cSld>")),
            ("ppt/slideLayouts/_rels/slideLayout1.xml.rels", rels([("rId1", "slideMaster", "../slideMasters/slideMaster1.xml")])),
            ("ppt/slideMasters/slideMaster1.xml", xml("sldMaster", "<p:cSld><p:bg><p:bgRef idx=\"1001\"><a:schemeClr val=\"bg1\"/></p:bgRef></p:bg><p:spTree>" + box("Bar", 0, 6_000_000, 12_192_000, 200_000, "", props: "<a:solidFill><a:schemeClr val=\"accent1\"/></a:solidFill>") + "</p:spTree></p:cSld><p:clrMap bg1=\"lt1\" tx1=\"dk1\" bg2=\"lt2\" tx2=\"dk2\" accent1=\"accent1\"/><p:txStyles><p:titleStyle><a:lvl1pPr algn=\"ctr\"><a:defRPr sz=\"4400\"><a:solidFill><a:schemeClr val=\"tx1\"/></a:solidFill><a:latin typeface=\"+mj-lt\"/></a:defRPr></a:lvl1pPr></p:titleStyle></p:txStyles>")),
            ("ppt/slideMasters/_rels/slideMaster1.xml.rels", rels([("rId1", "theme", "../theme/theme1.xml")])),
            ("ppt/theme/theme1.xml", Data(theme.utf8)), ("ppt/media/image1.png", Scratch.png(320, 180)),
            ("ppt/notesSlides/notesSlide1.xml", xml("notes", "<p:cSld><p:spTree>" + box("Notes", 0, 0, 0, 0, par("Speak slowly", ">"), ph: "<p:ph type=\"body\" idx=\"1\"/>") + "</p:spTree></p:cSld>"))
        ]
        change(&files)
        return try zipped(s, files, name)
    }
}

@Suite struct DocumentImports {
    @Test func plainTextAndRTF() throws {
        let s = try Scratch()
        #expect(try TextImport.text(of: s.write("a.txt", "строка\n\nдве".data(using: .windowsCP1251)!)) == "строка\n\nдве")
        let rtf = NSAttributedString(string: "One\nTwo\n\nՏուն", attributes: [.font: NSFont.systemFont(ofSize: 20)]).rtfData!
        #expect(try TextImport.text(of: s.write("b.rtf", rtf)) == "One\nTwo\n\nՏուն")
        #expect(throws: ImportError.empty("c.txt")) { try TextImport.text(of: s.write("c.txt", " \n ")) }
        #expect(throws: ImportError.oldOffice("d.doc")) { try TextImport.text(of: s.write("d.doc", "x")) }
        #expect(throws: (any Error).self) { try TextImport.text(of: s("absent.txt")) }
    }
    @Test func wordDocuments() throws {
        let s = try Scratch()
        func p(_ t: String) -> String { "<w:p><w:r><w:rPr><w:b/></w:rPr><w:t>\(t)</w:t></w:r></w:p>" }
        let body = p("Verse 1") + "<w:p><w:r><w:t xml:space=\"preserve\">one </w:t></w:r><w:hyperlink><w:r><w:t>two</w:t></w:r></w:hyperlink><w:r><w:br/><w:t>three</w:t></w:r><w:del><w:r><w:delText>gone</w:delText></w:r></w:del></w:p><w:p/>" + p("four") + "<w:tbl><w:tr><w:tc>" + p("cell") + "</w:tc></w:tr></w:tbl><w:sectPr/>"
        func doc(_ b: String) -> Data { Data("<?xml version=\"1.0\"?><w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"><w:body>\(b)</w:body></w:document>".utf8) }
        let t = try TextImport.text(of: zipped(s, [("[Content_Types].xml", Data()), ("word/document.xml", doc(body))], "a.docx"))
        #expect(t == "Verse 1\none two\nthree\n\nfour\ncell\n")
        #expect(LyricParser.parse(t).sections == [.init(name: "Verse 1", slides: [["one two\nthree"], ["four\ncell"]])])
        #expect(throws: ImportError.unreadable("b.docx")) { try TextImport.text(of: zipped(s, [("other", Data())], "b.docx")) }
        #expect(throws: XMLStream.Failure.damaged) { try TextImport.text(of: zipped(s, [("word/document.xml", Data("<w:doc".utf8))], "c.docx")) }
        #expect(throws: ArchiveError.notAnArchive) { try TextImport.text(of: s.write("d.docx", "nonsense")) }
        let evil = try s.write("e.docx", patched(Data(contentsOf: zipped(s, [("aa/bb.xml", Data()), ("word/document.xml", doc(p("x")))])), "aa/bb.xml", "../bb.xml"))
        #expect(throws: ArchiveError.unsafePath("../bb.xml")) { try TextImport.text(of: evil) }
    }

    @Test func powerPointKeepsItsLayout() throws {
        let s = try Scratch(), r = try PowerPoint.read(Deck.write(s), mode: .layout, builder: DeckBuilder(), mediaFolder: s("Media"))
        let p = try ProPresentation(data: r.presentation.encoded())
        #expect(p.name == "Talk"); #expect(p.cues.count == 2); #expect(p.cues.map(\.isEnabled) == [true, false])
        let one = try #require(p.cues[0].slide)
        #expect(one.size == ProSize(1920, 1080)); #expect(one.background == .white)
        #expect(one.elements.map(\.name) == ["Bar", "Title 1", "Photo", "Inner"]) // the date placeholder is left out
        let title = one.elements[1]
        #expect(Plain.text(title) == "Quarterly walk\nin the park"); #expect(title.frame == ProRect(96, 54, 1728, 216)) // from the layout
        let a = try #require(NSAttributedString(rtf: title.rtf ?? Data(), documentAttributes: nil)), f = try #require(a.attribute(.font, at: 0, effectiveRange: nil) as? NSFont)
        #expect(f.familyName == "Georgia"); #expect(abs(f.pointSize - 88) < 0.5); #expect(f.fontDescriptor.symbolicTraits.contains(.bold))
        #expect((a.attribute(.paragraphStyle, at: 0, effectiveRange: nil) as? NSParagraphStyle)?.alignment == .center)
        let photo = one.elements[2], file = try #require(photo.fillMedia?.url)
        #expect(photo.frame == ProRect(960, 540, 480, 270)); #expect(file.path.hasPrefix(s("Media/Talk").path)); #expect(try Data(contentsOf: file) == Scratch.png(320, 180))
        let inner = one.elements[3].frame
        #expect([inner.x, inner.y, inner.width, inner.height].map { ($0 * 10).rounded() } == [6299, 1575, 3150, 1575]) // moved and scaled by its group
        #expect(one.elements[3].fillColor == ProColor(1, 0, 0))
        #expect(NSAttributedString(rtf: p.cues[0].slide?.notesRTF ?? Data(), documentAttributes: nil)?.string == "Speak slowly")
        let two = try #require(p.cues[1].slide), body = try #require(two.elements.first { $0.name == "Body" })
        #expect([two.background.r, two.background.g, two.background.b].map { ($0 * 255).rounded() } == [0x33, 0x66, 0x99]); #expect(Plain.text(body) == "• Bring water"); #expect(body.textColor == ProColor(0, 1, 0))
        #expect(r.notes == ["1 × chart could not be carried over."])
    }
    @Test func powerPointAsText() throws {
        let s = try Scratch(), r = try PowerPoint.read(Deck.write(s), mode: .text, builder: DeckBuilder(), mediaFolder: s("Media"))
        #expect(texts(r.presentation) == [["Quarterly walk\nin the park"], ["Bring water"]])
        #expect(!FileManager.default.fileExists(atPath: s("Media/Talk").path))
    }
    @Test func damagedPowerPoint() throws {
        let s = try Scratch()
        #expect(throws: ImportError.unreadable("a.pptx")) { try PowerPoint.read(s.write("a.pptx", "nonsense"), mode: .layout, builder: DeckBuilder(), mediaFolder: s("M")) }
        #expect(throws: ImportError.locked("b.pptx")) { try PowerPoint.read(s.write("b.pptx", Data([0xD0, 0xCF, 0x11, 0xE0, 1, 2, 3, 4])), mode: .layout, builder: DeckBuilder(), mediaFolder: s("M")) }
        let half = try PowerPoint.read(Deck.write(s, "c.pptx") { $0.removeAll { $0.0 == "ppt/slides/slide2.xml" || $0.0 == "ppt/media/image1.png" } }, mode: .layout, builder: DeckBuilder(), mediaFolder: s("M"))
        #expect(half.presentation.cues.count == 1); #expect(half.notes.contains("1 slide could not be read.")); #expect(half.notes.contains("1 × linked picture could not be carried over."))
        let broken = try PowerPoint.read(Deck.write(s, "d.pptx") { f in for i in f.indices where f[i].0.hasSuffix(".png") { f[i].1 = Data("no picture".utf8) } }, mode: .layout, builder: DeckBuilder(), mediaFolder: s("M"))
        #expect(broken.notes.contains("1 × damaged picture could not be carried over."))
        #expect(throws: ImportError.unreadable("e.pptx")) { try PowerPoint.read(Deck.write(s, "e.pptx") { $0.removeAll { $0.0.hasPrefix("ppt/slides/") } }, mode: .layout, builder: DeckBuilder(), mediaFolder: s("M")) }
        #expect(try FileManager.default.contentsOfDirectory(atPath: s("M").path).allSatisfy { !$0.hasPrefix(".") })
    }

    private func pdf(_ s: Scratch, _ name: String, pages: Int, password: String? = nil) throws -> URL {
        var r = CGRect(x: 0, y: 0, width: 400, height: 200); let u = s(name)
        let c = CGContext(u as CFURL, mediaBox: &r, password.map { [kCGPDFContextUserPassword: $0, kCGPDFContextOwnerPassword: $0] as CFDictionary })!
        for i in 0..<pages { c.beginPDFPage(nil); c.setFillColor(i == 0 ? NSColor.red.cgColor : NSColor.blue.cgColor); c.fill(CGRect(x: 0, y: 0, width: 200, height: 200)); c.endPDFPage() }
        c.closePDF(); return u
    }
    @Test func pdfPagesBecomeSlides() throws {
        let s = try Scratch(), p = try PictureImport.pdf(pdf(s, "Pages.pdf", pages: 2), builder: DeckBuilder(), mediaFolder: s("Media"))
        #expect(p.name == "Pages"); #expect(p.cues.count == 2)
        let e = try #require(p.cues[0].slide?.elements.first), u = try #require(e.fillMedia?.url)
        #expect(e.frame == ProRect(0, 60, 1920, 960)); #expect(MediaSearch.pictureSize(u) == ProSize(3200, 1600))
        let c = try #require(NSBitmapImageRep(data: Data(contentsOf: u))?.colorAt(x: 100, y: 800)?.usingColorSpace(.sRGB))
        #expect(c.redComponent > 0.9 && c.blueComponent < 0.3)
        #expect(throws: ImportError.locked("Locked.pdf")) { try PictureImport.pdf(pdf(s, "Locked.pdf", pages: 1, password: "x"), builder: DeckBuilder(), mediaFolder: s("Media")) }
        #expect(throws: ImportError.unreadable("bad.pdf")) { try PictureImport.pdf(s.write("bad.pdf", "%PDF-nothing"), builder: DeckBuilder(), mediaFolder: s("Media")) }
        #expect(throws: CancellationError.self) { try PictureImport.pdf(pdf(s, "Stop.pdf", pages: 3), builder: DeckBuilder(), mediaFolder: s("Media"), isCancelled: { true }) }
        #expect(try FileManager.default.contentsOfDirectory(atPath: s("Media").path) == ["Pages"])
    }
    @Test func picturesBecomeSlides() throws {
        let s = try Scratch(), a = try s.picture("one/View.png", 1000, 1000), b = try s.picture("two/View.png", 1920, 1080, .systemRed), bad = try s.write("note.png", "text")
        let before = try Tree.fingerprint(s("one"))
        let (p, skipped) = try PictureImport.pictures([a, bad, b], title: "Views", builder: DeckBuilder(), fills: false, mediaFolder: s("Media"), copies: true)
        #expect(skipped == ["note.png"]); #expect(p.cues.count == 2)
        let e = p.cues.compactMap { $0.slide?.elements.first }
        #expect(e[0].frame == ProRect(420, 0, 1080, 1080)); #expect(e.map { $0.fillMedia!.url!.lastPathComponent } == ["View.png", "View 2.png"])
        #expect(try Data(contentsOf: e[1].fillMedia!.url!) == Data(contentsOf: b)); #expect(try Tree.fingerprint(s("one")) == before)
        let linked = try PictureImport.pictures([a, b], title: "Linked", builder: DeckBuilder(), fills: false, mediaFolder: s("Media"))
        #expect(linked.0.cues.compactMap { $0.slide?.elements.first?.fillMedia?.url?.path } == [a, b].map(\.standardizedFileURL.path)); #expect(try FileManager.default.contentsOfDirectory(atPath: s("Media").path) == ["Views"])
        #expect(try PictureImport.pictures([a], title: "Fill", builder: DeckBuilder(), fills: true, mediaFolder: s("Media")).0.cues[0].slide?.elements[0].frame == ProRect(0, -420, 1920, 1920))
        #expect(throws: ImportError.self) { try PictureImport.pictures([bad], title: "None", builder: DeckBuilder(), fills: false, mediaFolder: s("Media")) }
    }
}
