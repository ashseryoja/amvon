import AppKit
import Combine
import Core
import ProFormat
import Render
import UniformTypeIdentifiers

enum CanvasTool: Equatable { case select, pen, freehand, points(String) }

/// State and operations of one open canvas. Every change goes to the host as one undo step per gesture.
@MainActor final class SlideEditor: ObservableObject {
    let context: AppContext, host: EditorHost
    @Published private(set) var slideID: String?
    /// What the canvas shows: the host's slide plus the gesture in progress.
    @Published private(set) var slide = ProSlide(size: ProSize(1920, 1080))
    /// Back to front order does not matter here.
    @Published var selection: Set<String> = [] { didSet { if selection != oldValue { if case .points(let id) = tool, !selection.contains(id) { tool = .select } } } }
    @Published var tool = CanvasTool.select
    @Published private(set) var slides: [HostSlide] = []
    /// Set while words are typed in place.
    @Published var typing: TypingSession?
    /// Style to put on, copied from an object.
    static var copiedStyle: ProElement?
    /// Asks the canvas to show the whole slide or the actual size.
    let zoomRequest = PassthroughSubject<Double?, Never>()
    /// View points per slide unit, kept by the canvas.
    var currentZoom = 0.5 { didSet { if currentZoom != oldValue { zoomed.send(currentZoom) } } }
    let zoomed = PassthroughSubject<Double, Never>()
    private var bag: Set<AnyCancellable> = []
    private var pending: String?
    private var follow: AnyCancellable?
    private var poll: Timer?

    init(_ c: AppContext, _ h: EditorHost, slide id: String? = nil) {
        context = c; host = h
        slides = h.slides
        show(id.flatMap { id in slides.contains { $0.id == id } ? id : nil } ?? slides.first?.id)
        h.changes.receive(on: DispatchQueue.main).sink { [weak self] in self?.reload() }.store(in: &bag)
        NotificationCenter.default.publisher(for: NSApplication.willTerminateNotification).sink { [weak self] _ in MainActor.assumeIsolated { guard let self else { return }; self.endTyping(); self.flush(); self.host.saveNow() } }.store(in: &bag)
    }

    // MARK: Slides
    func show(_ id: String?) {
        endTyping(); flush()
        guard id != slideID || id == nil else { return }
        slideID = id; selection = []; tool = .select
        slide = id.flatMap(host.slide) ?? ProSlide(size: slide.size)
    }
    func reload() {
        let now = host.slides
        if now != slides { slides = now }
        guard pending == nil else { return }
        guard let id = slideID, let s = host.slide(id) else { slideID = nil; if let first = slides.first { show(first.id) }; return }
        if s != slide { slide = s; let ids = Set(s.elements.map(\.id)); if !selection.isSubset(of: ids) { selection.formIntersection(ids) } }
        if let t = typing { if let e = s.element(t.id), !t.isStale(e) { return }; typing = nil; t.discard() }
    }
    func addSlide(copying: Bool = false) {
        endTyping(); flush()
        var s: ProSlide?
        if copying { s = slide } else if let old = slideID.flatMap(host.slide) {
            // A new slide starts with the same text boxes, empty, so its look matches its neighbour.
            var n = old; n.elements = old.elements.filter(\.isTextBox).map { e in var e = e; let look = RichText.baseAttributes(e); RichText.store(NSAttributedString(), in: &e, emptyStyle: look); return e }; n.notesRTF = nil; n.transition = nil
            s = n
        }
        if let id = host.insert(s, after: slideID, copying ? "Duplicate slide" : "Add slide") { reload(); show(id) }
    }
    func deleteSlide() {
        endTyping(); flush()
        guard let id = slideID, slides.count > 1, let i = slides.firstIndex(where: { $0.id == id }) else { return }
        let next = slides[i == slides.count - 1 ? i - 1 : i + 1].id
        host.remove([id]); reload(); show(next)
    }
    func step(_ d: Int) {
        guard let i = slides.firstIndex(where: { $0.id == slideID }), slides.indices.contains(i + d) else { return }
        show(slides[i + d].id)
    }

    // MARK: Changes
    /// Changes the slide. While the mouse button is down (dragging a slider or a colour) steps are gathered into one.
    func apply(_ name: String, _ change: (inout ProSlide) -> Void) {
        guard slideID != nil else { return }
        if let p = pending, p != name { commit() }
        var s = slide; change(&s)
        guard s != slide else { return }
        slide = s; pending = name
        if NSEvent.pressedMouseButtons & 1 == 0 { commit(); return }
        guard poll == nil else { return }
        let t = Timer(timeInterval: 0.05, repeats: true) { [weak self] _ in MainActor.assumeIsolated { if NSEvent.pressedMouseButtons & 1 == 0 { self?.commit() } } }
        RunLoop.main.add(t, forMode: .common); poll = t
    }
    /// Shows a gesture in progress; `commit` or `cancel` must follow.
    func preview(_ name: String, _ s: ProSlide) { pending = name; if s != slide { slide = s } }
    func commit() {
        poll?.invalidate(); poll = nil
        guard let name = pending, let id = slideID else { return }
        pending = nil
        host.replace(id, with: slide, name)
    }
    func cancel() { poll?.invalidate(); poll = nil; pending = nil; if let s = slideID.flatMap(host.slide) { slide = s } }
    func flush() { if pending != nil { commit() } }

    var elements: [ProElement] { slide.elements }
    var selected: [ProElement] { slide.elements.filter { selection.contains($0.id) } }
    /// Changes each selected object that is not locked.
    func applySelected(_ name: String, includingLocked: Bool = false, _ change: (inout ProElement) -> Void) {
        let ids = selection
        apply(name) { s in
            var list = s.elements
            for i in list.indices where ids.contains(list[i].id) && (includingLocked || !list[i].isLocked) { change(&list[i]) }
            if list != s.elements { s.elements = list }
        }
    }

    // MARK: Text
    /// Changes text attributes: of the letters selected while typing, otherwise of whole boxes.
    func style(_ name: String, paragraphs: Bool = false, _ change: @escaping (inout [NSAttributedString.Key: Any]) -> Void) {
        if let t = typing { t.style(paragraphs: paragraphs, change); return }
        let ids = Set(written.map(\.id))
        applySelected(name) { e in if ids.contains(e.id) { Self.restyle(&e, change); Self.settle(&e) } }
    }
    /// Changes how big the words of the selected boxes get. Ends typing, because the sizes of what is typed may change.
    func fit(_ change: @escaping (inout TextFit) -> Void) {
        endTyping()
        applySelected("Text size") { e in guard e.isTextBox || e.rtf != nil else { return }; TextFit.edit(&e, change); Self.settle(&e) }
    }
    /// The selected objects whose words a style is about: text boxes, or shapes when only shapes are selected.
    private var written: [ProElement] { let all = selected.filter { $0.rtf != nil || $0.isTextBox }, boxes = all.filter(\.isTextBox); return boxes.isEmpty ? all : boxes }
    static func restyle(_ e: inout ProElement, _ change: (inout [NSAttributedString.Key: Any]) -> Void) {
        let s = RichText.styled(e)
        guard s.length > 0 else { var a = RichText.baseAttributes(e); change(&a); RichText.store(NSAttributedString(), in: &e, emptyStyle: a); return }
        let m = NSMutableAttributedString(attributedString: s)
        TypingSession.change(m, m.fullRange, change)
        RichText.store(m, in: &e)
    }
    /// The value all selected objects share, or nil when they differ.
    func common<T: Equatable>(_ get: (ProElement) -> T) -> T? { let v = selected.map(get); return v.dropFirst().allSatisfy { $0 == v[0] } ? v.first : nil }
    /// Attributes to show in the inspector, one set per run in use.
    var textAttributes: [[NSAttributedString.Key: Any]] {
        if let t = typing { return t.attributes }
        return written.flatMap { e -> [[NSAttributedString.Key: Any]] in
            let s = RichText.styled(e)
            guard s.length > 0 else { return [RichText.baseAttributes(e)] }
            var out: [[NSAttributedString.Key: Any]] = []; s.enumerateAttributes(in: s.fullRange) { a, _, _ in out.append(a) }
            return out
        }
    }
    func beginTyping(_ id: String, selectAll: Bool = false) {
        guard let e = slide.element(id), !e.isLocked, typing?.id != id else { return }
        endTyping(); flush(); selection = [id]; tool = .select
        let t = TypingSession(self, e, selectAll: selectAll); typing = t
        follow = t.$revision.dropFirst().sink { [weak self] _ in self?.objectWillChange.send() }
    }
    func endTyping() {
        guard let t = typing else { return }
        typing = nil
        t.finish()
    }

    // MARK: Objects
    func insert(_ list: [ProElement], _ name: String, select: Bool = true) {
        endTyping()
        apply(name) { $0.elements += list }
        if select { selection = Set(list.map(\.id)) }
    }
    func center(_ w: Double, _ h: Double) -> ProRect { ProRect(((slide.size.width - w) / 2).rounded(), ((slide.size.height - h) / 2).rounded(), w, h) }
    func insertText() {
        let e = ProElement.text("Text", frame: center(min(900, slide.size.width * 0.6), 160), name: freeName("Text"))
        insert([e], "Add text"); beginTyping(e.id, selectAll: true)
    }
    func insertShape(_ s: ProShape, name: String) {
        var side = min(slide.size.width, slide.size.height) * 0.35, w = side, h = side
        switch s { case .rectangle, .rounded: w = side * 1.6; case .arrow, .doubleArrow: w = side * 1.6; h = side * 0.7; default: break }
        side = 0
        var e = ProElement.shape(freeName(name), frame: center(w.rounded(), h.rounded()))
        e.setShape(s); insert([e], "Add shape")
    }
    func insertLine(arrow: Bool = false) {
        var e = ProElement.shape(freeName("Line"), frame: center((slide.size.width * 0.4).rounded(), 10))
        e.fillEnabled = false; e.strokeEnabled = true; e.strokeWidth = 6; e.strokeColor = .white
        e.setPath([ProPathPoint(0, 0.5), ProPathPoint(1, 0.5)], closed: false); insert([e], "Add line")
    }
    /// Adds a drawn outline given in slide coordinates.
    func insertPath(_ pts: [ProPathPoint], closed: Bool) {
        guard pts.count > 1 else { return }
        let box = SlideRenderer.path(pts, closed: closed, in: CGRect(x: 0, y: 0, width: 1, height: 1)).boundingBoxOfPath
        let f = ProRect(box.minX, box.minY, max(1, box.width), max(1, box.height))
        var e = ProElement.shape(freeName("Path"), frame: f)
        e.setPath(pts.map { $0.map { (($0 - f.x) / f.width, ($1 - f.y) / f.height) } }, closed: closed)
        if !closed { e.fillEnabled = false; e.strokeEnabled = true; e.strokeWidth = 6; e.strokeColor = .white }
        insert([e], "Draw path")
    }
    /// The slide links to the files where they are; see `Workspace.home`. `passing`: they are about to disappear and are copied.
    func insertFiles(_ urls: [URL], at point: CGPoint? = nil, passing: Bool = false) {
        var list: [ProElement] = []
        for u in urls { if let e = Self.object(for: u, in: context, slide: slide, name: freeName(u.deletingPathExtension().lastPathComponent), at: point, passing: passing) { list.append(e) } }
        if !list.isEmpty { insert(list, list.count == 1 ? "Add media" : "Add \(list.count) media") }
    }
    static func object(for url: URL, in context: AppContext, slide: ProSlide, name: String, at point: CGPoint?, passing: Bool = false) -> ProElement? {
        guard let kind = UTType(filenameExtension: url.pathExtension), kind.conforms(to: .image) || kind.conforms(to: .audiovisualContent) else { return nil }
        guard let home = try? context.workspace.home(for: url, passing: passing), let img = ImageCache.shared.image(home) else { return nil }
        let size = kind.conforms(to: .image) ? MediaKeeper.pixels(home) ?? ProSize(Double(img.width), Double(img.height)) : ProSize(Double(img.width), Double(img.height))
        let k = min(1, slide.size.width * 0.8 / size.width, slide.size.height * 0.8 / size.height), w = (size.width * k).rounded(), h = (size.height * k).rounded()
        let c = point ?? CGPoint(x: slide.size.width / 2, y: slide.size.height / 2)
        var e = ProElement.shape(name, frame: ProRect((c.x - w / 2).rounded(), (c.y - h / 2).rounded(), w, h))
        e.fill(with: ProMedia(url: home, content: kind.conforms(to: .image) ? .image : .video, size: size)); e.isAspectLocked = true
        return e
    }
    func freeName(_ base: String) -> String {
        let used = Set(elements.map(\.name)); if !used.contains(base) { return base }
        return (2...).lazy.map { "\(base) \($0)" }.first { !used.contains($0) }!
    }
    func delete() {
        let ids = selected.filter { !$0.isLocked }.map(\.id); guard !ids.isEmpty else { return }
        apply(ids.count == 1 ? "Delete object" : "Delete objects") { s in
            let gone = s.elements.filter { ids.contains($0.id) }, builds = Set(gone.flatMap { [$0.buildIn?.id, $0.buildOut?.id].compactMap { $0 } })
            s.elements.removeAll { ids.contains($0.id) }
            if !builds.isEmpty { s.buildOrder = s.buildOrder.filter { !builds.contains($0) } }
        }
        selection.subtract(ids)
    }
    func duplicate(shift: Double = 20) {
        let copies = selected.map { var e = $0.withNewIdentity().element; e.name = freeName(e.name.isEmpty ? "Object" : e.name); let f = e.frame; e.frame = ProRect(f.x + shift, f.y + shift, f.width, f.height); return e }
        guard !copies.isEmpty else { return }
        insert(copies, copies.count == 1 ? "Duplicate object" : "Duplicate objects")
    }
    func selectAll() { selection = Set(elements.filter { !$0.isLocked && !$0.isHidden }.map(\.id)) }
    func selectNext(_ d: Int) {
        let list = elements.filter { !$0.isHidden }; guard !list.isEmpty else { return }
        let i = list.firstIndex { selection.contains($0.id) }.map { ($0 + d + list.count) % list.count } ?? (d > 0 ? 0 : list.count - 1)
        selection = [list[i].id]
    }

    // MARK: Order, alignment
    enum Order { case front, forward, backward, back }
    func arrange(_ o: Order) {
        let ids = selection; guard !ids.isEmpty else { return }
        apply("Change order") { s in
            var l = s.elements
            switch o {
            case .front: l = l.filter { !ids.contains($0.id) } + l.filter { ids.contains($0.id) }
            case .back: l = l.filter { ids.contains($0.id) } + l.filter { !ids.contains($0.id) }
            case .forward: for i in l.indices.reversed() where ids.contains(l[i].id) && i + 1 < l.count && !ids.contains(l[i + 1].id) { l.swapAt(i, i + 1) }
            case .backward: for i in l.indices where ids.contains(l[i].id) && i > 0 && !ids.contains(l[i - 1].id) { l.swapAt(i, i - 1) }
            }
            if l != s.elements { s.elements = l }
        }
    }
    /// Moves an object in the list, front first as shown there.
    func move(_ id: String, before target: String?) {
        apply("Change order") { s in
            var l = Array(s.elements.reversed()); guard let i = l.firstIndex(where: { $0.id == id }), id != target else { return }
            let e = l.remove(at: i); l.insert(e, at: target.flatMap { t in l.firstIndex { $0.id == t } } ?? l.count)
            s.elements = l.reversed()
        }
    }
    enum Edge { case left, centerX, right, top, centerY, bottom }
    /// One object aligns to the slide, several to each other.
    func align(_ e: Edge, toSlide: Bool? = nil) {
        let list = selected.filter { !$0.isLocked }; guard !list.isEmpty else { return }
        let box = toSlide ?? (list.count == 1) ? CGRect(x: 0, y: 0, width: slide.size.width, height: slide.size.height) : list.map(\.bounds).reduce(.null) { $0.union($1) }
        applySelected("Align") { o in
            let b = o.bounds; var f = o.frame
            switch e {
            case .left: f.x += box.minX - b.minX; case .centerX: f.x += box.midX - b.midX; case .right: f.x += box.maxX - b.maxX
            case .top: f.y += box.minY - b.minY; case .centerY: f.y += box.midY - b.midY; case .bottom: f.y += box.maxY - b.maxY
            }
            o.setFrame(f)
        }
    }
    /// Equal gaps between three or more objects.
    func distribute(horizontally h: Bool) {
        let list = selected.filter { !$0.isLocked }.sorted { h ? $0.bounds.midX < $1.bounds.midX : $0.bounds.midY < $1.bounds.midY }
        guard list.count > 2, let a = list.first?.bounds, let z = list.last?.bounds else { return }
        let sizes = list.map { h ? $0.bounds.width : $0.bounds.height }, span = h ? z.maxX - a.minX : z.maxY - a.minY, gap = (span - sizes.reduce(0, +)) / Double(list.count - 1)
        var at = h ? a.minX : a.minY, place: [String: Double] = [:]
        for (e, size) in zip(list, sizes) { place[e.id] = at; at += size + gap }
        applySelected("Distribute") { e in
            guard let p = place[e.id] else { return }
            var f = e.frame; if h { f.x += p - e.bounds.minX } else { f.y += p - e.bounds.minY }; e.setFrame(f)
        }
    }
    func fillSlide() { let s = slide.size; applySelected("Fill slide") { $0.setFrame(ProRect(0, 0, s.width, s.height)) } }
    /// Makes a growing box exactly as tall as its text.
    nonisolated static func settle(_ e: inout ProElement) {
        guard e.textScaling == .container, e.isTextBox else { return }
        let l = TextLayout(e), m = e.margins, h = (l.height + m.top + m.bottom).rounded(.up); var f = e.frame
        guard l.height > 0, abs(h - f.height) > 0.5 else { return }
        switch e.verticalAlignment { case .top: break; case .middle: f.y += (f.height - h) / 2; case .bottom: f.y += f.height - h }
        f.height = h; e.setFrame(f)
    }

    // MARK: Clipboard
    static let clip = NSPasteboard.PasteboardType("app.amvon.objects")
    /// Where Copy and Paste go. Tests have one of their own.
    var board = NSPasteboard.general
    func copy(to p: NSPasteboard? = nil) {
        let p = p ?? board, list = selected; guard !list.isEmpty else { return }
        var m = WireMessage(); m.set(1, messages: list.map(\.raw)); m.set(2, string: slideID)
        p.clearContents(); p.setData(m.encoded(), forType: Self.clip)
        let text = list.map(RichText.plain).filter { !$0.isEmpty }.joined(separator: "\n"); if !text.isEmpty { p.setString(text, forType: .string) }
    }
    func cut() { copy(); delete() }
    /// Slides copied in the list of slides, in Show or on the Bible page come in behind this one.
    func pasteSlides(from p: NSPasteboard? = nil) {
        guard host.canAddSlides, let clip = SlideClip.read(p ?? board) else { return }
        endTyping(); flush()
        if let first = host.paste(clip, after: slideID).first { reload(); show(first) }
    }
    func copySlide(_ id: String) { flush(); if let d = host.document { SlideClip([id], from: d.content)?.write(to: board) } }
    func paste(from other: NSPasteboard? = nil) {
        let p = other ?? board
        if let d = p.data(forType: Self.clip), let m = try? WireMessage(data: d) {
            let same = m.string(2) == slideID
            let list = m.messages(1).map { raw in var e = ProElement(raw: raw).withNewIdentity().element; if same { let f = e.frame; e.frame = ProRect(f.x + 20, f.y + 20, f.width, f.height) }; return e }
            insert(list, list.count == 1 ? "Paste object" : "Paste objects")
        } else if host.canAddSlides, SlideClip.isOn(p) { pasteSlides(from: p)
        } else if let urls = p.readObjects(forClasses: [NSURL.self], options: [.urlReadingFileURLsOnly: true]) as? [URL], !urls.isEmpty { insertFiles(urls)
        } else if let img = p.data(forType: .png) ?? p.data(forType: .tiff).flatMap({ NSBitmapImageRep(data: $0)?.representation(using: .png, properties: [:]) }) {
            let u = FileManager.default.temporaryDirectory.appendingPathComponent("Pasted picture \(Int(Date().timeIntervalSince1970)).png")
            if (try? img.write(to: u)) != nil { insertFiles([u], passing: true); try? FileManager.default.removeItem(at: u) }
        } else if let s = p.string(forType: .string), !s.isEmpty {
            let e = ProElement.text(s, frame: center(slide.size.width * 0.8, slide.size.height * 0.5), name: freeName("Text")); insert([e], "Paste text")
        }
    }
    func copyStyle() { Self.copiedStyle = selected.first; objectWillChange.send() }
    func pasteStyle() { guard let s = Self.copiedStyle else { return }; endTyping(); applySelected("Paste style") { $0.adoptStyle(of: s, place: false) } }
}

extension ProElement {
    static func text(_ s: String, frame: ProRect, name: String, font: String = "Helvetica Neue", size: Double = 42) -> ProElement {
        var e = ProElement(name: name, frame: frame, rtf: Data())
        e.raw.set(4, int: 2)
        RichText.store(NSAttributedString(string: s, attributes: RichText.attributes(font: font, size: size, color: .white)), in: &e)
        e.raw.edit([1, 13]) { m in m.edit([4]) { t in t.set(2, double: 315); t.set(3, double: 5); t.set(4, double: 5); t.set(5, message: ProColor.black.raw); t.set(6, double: 0.75) } }
        e.scroller = ProScroller(); e.raw.edit([9]) { $0.set(1, nil) }
        return e
    }
    static func shape(_ name: String, frame: ProRect) -> ProElement {
        var e = ProElement(name: name, frame: frame)
        e.raw.set(4, nil); e.fillEnabled = true; e.fill(with: ProColor(0.18, 0.44, 0.60)); e.rtf = NSAttributedString().rtfData
        return e
    }
    var rect: CGRect { CGRect(x: frame.x, y: frame.y, width: frame.width, height: frame.height) }
    /// The upright box around the object as it stands, rotation included.
    var bounds: CGRect { rect.applying(SlideRenderer.transform(self, in: rect)) }
    /// Name for lists: its own, otherwise its first words or its kind.
    var title: String {
        if !name.isEmpty { return name }
        let words = RichText.plain(self).split(whereSeparator: \.isNewline).first.map(String.init) ?? ""
        return !words.isEmpty ? words : isTextBox ? "Text" : fillMedia != nil ? "Media" : "Shape"
    }
    var symbol: String {
        if isTextBox { return textLink != nil ? "link" : "textformat" }
        if let m = fillMedia { return m.content == .video ? "film" : "photo" }
        switch shape { case .ellipse: return "circle"; case .triangle, .rightTriangle: return "triangle"; case .rhombus: return "diamond"; case .star: return "star"; case .polygon: return "hexagon"; case .arrow, .doubleArrow: return "arrow.right"; case .custom: return isPathClosed ? "scribble" : "line.diagonal"; default: return "rectangle" }
    }
}
extension ProPathPoint {
    init(_ x: Double, _ y: Double) { self.init(x: x, y: y, inX: x, inY: y, outX: x, outY: y) }
    func map(_ f: (Double, Double) -> (Double, Double)) -> ProPathPoint { let a = f(x, y), b = f(inX, inY), c = f(outX, outY); return ProPathPoint(x: a.0, y: a.1, inX: b.0, inY: b.1, outX: c.0, outY: c.1) }
}

enum MediaKeeper {
    static func pixels(_ url: URL) -> ProSize? {
        guard let s = CGImageSourceCreateWithURL(url as CFURL, nil), let p = CGImageSourceCopyPropertiesAtIndex(s, 0, nil) as? [CFString: Any], let w = p[kCGImagePropertyPixelWidth] as? Double, let h = p[kCGImagePropertyPixelHeight] as? Double else { return nil }
        let turned = (p[kCGImagePropertyOrientation] as? Int ?? 1) > 4
        return turned ? ProSize(h, w) : ProSize(w, h)
    }
}
