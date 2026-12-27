import Foundation
import Core
import ProFormat

/// Result of converting one settings file: what we understood, and in plain words what we did not.
public struct Converted<T> { public var items: [T] = []; public var notes: [String] = []; public init(_ items: [T] = [], notes: [String] = []) { self.items = items; self.notes = notes } }

/// Reads ProPresenter's settings files. Field numbers were checked on a real workspace of version 21.4;
/// parts that no real file contained follow the published schema named in SPEC.md 10a and are marked “by schema”.
public enum ProPresenterConfig {
    static func id(_ m: WireMessage?) -> String { m?.string(1) ?? "" }
    static func uuid(_ m: WireMessage?) -> UUID { UUID(uuidString: id(m)) ?? UUID() }
    /// Color without alpha set means it was never chosen.
    static func color(_ m: WireMessage?) -> ProColor? { m.map(ProColor.init(raw:)).flatMap { $0 == ProColor(0, 0, 0, 0) ? nil : ProColor($0.r, $0.g, $0.b, $0.a == 0 ? 1 : $0.a) } }
    static func letter(_ index: Int?) -> String? { index.flatMap { (1...26).contains($0) ? String(UnicodeScalar(UInt8(64 + $0))) : nil } }

    public static func groups(_ d: Data) throws -> Converted<NamedColor> {
        Converted(try WireMessage(data: d).messages(1).compactMap { g in
            g.string(2).map { NamedColor($0, color(g.message(3)) ?? ProColor(0.35, 0.38, 0.43), key: letter(g.message(4)?.int(1))) }
        })
    }
    public static func labels(_ d: Data) throws -> Converted<NamedColor> {
        Converted(try WireMessage(data: d).messages(1).compactMap { l in l.string(2).map { NamedColor($0, color(l.message(3)) ?? ProColor(0.35, 0.38, 0.43)) } })
    }

    // MARK: Timers, messages
    public static func timers(_ d: Data) throws -> Converted<TimerSpec> {
        var out = Converted<TimerSpec>()
        for t in try WireMessage(data: d).messages(3) {
            let name = t.string(2) ?? "Timer", c = t.message(10)
            guard let kind = timerKind(c) else { out.notes.append("Timer “\(name)” has an unknown type."); continue }
            var s = TimerSpec(name: name, kind: kind)
            s.id = uuid(t.message(1)); s.allowsOverrun = c?.bool(4) ?? false
            out.items.append(s)
        }
        return out
    }
    static func timerKind(_ c: WireMessage?) -> TimerSpec.Kind? {
        guard let c else { return nil }
        if let m = c.message(1) { return .countdown(seconds: m.double(1) ?? 0) }
        if let m = c.message(2) { // by schema: seconds, with AM = 0, PM = 1, 24-hour = 2
            let t = m.double(1) ?? 0
            switch m.int(2) ?? 0 { case 0: return .until(secondsFromMidnight: t.truncatingRemainder(dividingBy: 43_200)); case 1: return .until(secondsFromMidnight: t.truncatingRemainder(dividingBy: 43_200) + 43_200); default: return .until(secondsFromMidnight: t) }
        }
        if let m = c.message(3) { return .elapsed(from: m.double(1) ?? 0, to: m.bool(3) ? m.double(2) ?? 0 : nil) }
        return nil
    }
    /// By schema.
    public static func messages(_ d: Data, themeName: (String) -> ThemeReference?) throws -> Converted<MessageSpec> {
        var out = Converted<MessageSpec>()
        for m in try WireMessage(data: d).messages(2) {
            let title = m.string(2) ?? "Message"
            var text = m.string(10) ?? ""
            for t in m.messages(11) {
                let id = self.id(t.message(1))
                let (name, token): (String, String) = if let x = t.message(3) { (x.string(1) ?? "", "timer:\(uuid(x.message(2)).uuidString)") } else if t.has(4) { ("Clock", "clock") } else { (t.message(2)?.string(1) ?? "", t.message(2)?.string(1) ?? "text") }
                for old in [id, name] where !old.isEmpty { for form in ["${\(old)}", "{\(old)}"] { text = text.replacingOccurrences(of: form, with: "{\(token)}") } }
            }
            var s = MessageSpec(name: title, template: text)
            s.id = uuid(m.message(1))
            if m.int(9) == 1 { s.autoClearAfter = m.double(3) }
            if m.int(9) == 2 { out.notes.append("Message “\(title)” clears itself when its timers end. Here it is cleared by hand.") }
            if let t = m.message(6) { s.themeSlide = themeName(id(t.message(3))); if s.themeSlide == nil { out.notes.append("The theme of message “\(title)” was not found.") } }
            out.items.append(s)
        }
        return out
    }

    // MARK: Props, masks, stage layouts
    public static func props(_ d: Data) throws -> Converted<PropSpec> {
        let doc = try WireMessage(data: d)
        var out = Converted<PropSpec>(), collection: [String: String] = [:]
        for c in doc.messages(4) { for i in c.messages(3) { collection[id(i.message(1)).uppercased()] = c.string(2) } }
        let common = transition(doc.message(3))
        for cue in doc.messages(2) {
            let name = cue.string(2) ?? "Prop"
            guard let slide = cue.messages(10).compactMap({ $0.at(23, 3) }).first, let canvas = slide.message(1) else { out.notes.append("Prop “\(name)” has no slide."); continue }
            var raw = WireMessage(); raw.set(1, message: canvas)
            var p = PropSpec(name: name, slide: raw.encoded())
            p.id = uuid(cue.message(1)); p.collection = collection[p.id.uuidString] ?? "Default"
            p.transition = transition(slide.message(2)) ?? common ?? Transition()
            if slide.bool(3) { p.autoClearAfter = slide.double(4) }
            out.items.append(p)
        }
        return out
    }
    /// Only the duration and the kinds that exist in both programs are carried over; anything else becomes a dissolve of the same length.
    static func transition(_ m: WireMessage?) -> Transition? {
        guard let m, m.has(1) || m.has(3) else { return nil }
        let name = (m.message(3)?.string(3) ?? "").lowercased(), t = m.double(1) ?? 0
        if t == 0 || name == "cut" { return Transition(.cut, duration: 0) }
        return Transition(name.contains("fade") && name.contains("black") ? .fadeThroughBlack : .dissolve, duration: t)
    }
    public static func masks(_ workspace: WireMessage) -> Converted<MaskSpec> { // by schema
        Converted(workspace.messages(4).compactMap { m in
            guard let slide = m.message(1) else { return nil }
            var raw = WireMessage(); raw.set(1, message: slide)
            var s = MaskSpec(name: m.string(2) ?? "Mask", slide: raw.encoded()); s.id = uuid(slide.message(7))
            return s
        })
    }
    public static func stageLayouts(_ d: Data) throws -> Converted<StageLayoutSpec> {
        var out = Converted<StageLayoutSpec>()
        for l in try WireMessage(data: d).messages(2) {
            var s = StageLayoutSpec(name: l.string(2) ?? "Stage layout")
            s.id = uuid(l.message(1))
            var holder = WireMessage(); holder.set(1, message: l.message(3))
            let slide = ProSlide(raw: holder)
            s.size = slide.size; if slide.drawsBackground { s.background = slide.background }
            for e in slide.elements {
                let link = e.raw.messages(6).first { $0.fields.first?.number != 9 }
                guard let content = stageContent(link, e) else {
                    if link != nil { out.notes.append("Stage layout “\(s.name)”: the box “\(e.name)” shows something Amvon has no counterpart for.") }
                    else if e.fillEnabled || e.strokeEnabled { out.notes.append("Stage layout “\(s.name)”: the shape “\(e.name.isEmpty ? "without a name" : e.name)” is decoration and was left out.") }
                    continue
                }
                var b = StageLayoutSpec.Box(content, frame: e.frame)
                b.id = UUID(uuidString: e.id) ?? UUID()
                if let f = e.fontName { b.font = f }; if let z = e.fontSize { b.size = z }; if let c = e.textColor { b.color = c }
                b.alignment = (e.alignment ?? .left).rawValue; b.fitsText = e.textScaling != .none
                s.boxes.append(b)
            }
            out.items.append(s)
        }
        return out
    }
    static func stageContent(_ link: WireMessage?, _ e: ProElement) -> StageLayoutSpec.Content? {
        guard let link, let f = link.fields.first else { let t = Plain.text(e); return t.isEmpty ? nil : .text(t) }
        let m = link.message(f.number)
        switch f.number {
        case 10: // current or next slide; its text or its notes
            let next = m?.int(1) == 1
            switch m?.int(2) ?? 0 { case 0: return next ? .nextSlideText : .currentSlideText; case 1: return next ? .nextNotes : .currentNotes; default: return nil }
        case 3: return .timer(uuid(m?.message(1)))
        case 4: return .clock
        case 5, 29: return .chordChart
        case 6: return .screenPreview(uuid(m?.message(1)))
        case 11: return .stageMessage
        case 12: return .videoCountdown
        case 13: return m?.int(1) == 1 ? .nextSlideImage : .currentSlideImage
        case 15: return (m?.int(1) ?? 0) == 0 ? .groupName : nil
        case 17: return .currentNotes
        case 20: return .captureStatus
        case 22: return .slideCount
        case 23: return .audioCountdown
        case 24: return .presentationName
        case 33: return .timecode
        default: return nil
        }
    }

    // MARK: Clearing
    static func layer(_ target: Int) -> OutputLayer? { switch target { case 1, 8: .audio; case 2: .media; case 3: .videoInput; case 4: .props; case 5: .slide; case 7: .messages; default: nil } }
    public static func clearGroups(_ d: Data) throws -> Converted<ClearGroupSpec> {
        var out = Converted<ClearGroupSpec>()
        for g in try WireMessage(data: d).messages(2) {
            let name = g.string(2) ?? "Clear"
            var layers: Set<OutputLayer> = []
            for t in g.messages(3) {
                if t.int(4) == 1 { layers.insert(.announcements) }
                else if (t.int(2) ?? 0) == 0 { layers.formUnion(Set(OutputLayer.allCases).subtracting([.mask])) }
                else if let l = layer(t.int(2)!) { layers.insert(l) }
                else { out.notes.append("Clear group “\(name)” also clears the logo layer, which Amvon does not have.") }
            }
            var s = ClearGroupSpec(name: name, layers: layers)
            s.id = uuid(g.message(1)); s.stopsTimelines = g.has(9); s.symbol = clearSymbols[g.int(6) ?? 0] ?? "xmark.circle.fill"
            out.items.append(s)
        }
        return out
    }
    private static let clearSymbols: [Int: String] = [1: "1.circle", 2: "2.circle", 3: "3.circle", 4: "4.circle", 5: "5.circle", 6: "6.circle", 7: "7.circle", 8: "8.circle", 9: "9.circle", 10: "0.circle", 11: "xmark.circle.fill", 12: "megaphone", 13: "play.fill", 14: "lightbulb",
        15: "sunglasses", 16: "arrow.right", 17: "target", 18: "star", 19: "sun.max", 20: "bell", 21: "paperclip", 22: "flask", 23: "eyeglasses", 24: "birthday.cake", 25: "rectangle.on.rectangle", 26: "graduationcap", 27: "camera.macro", 28: "heart", 29: "bubble.left", 30: "speaker.wave.2", 31: "cloud", 32: "exclamationmark.triangle"]
    private static let macroSymbols: [Int: String] = {
        var m = [1: "1.circle", 2: "2.circle", 3: "3.circle", 4: "4.circle", 5: "5.circle", 6: "6.circle", 7: "7.circle", 8: "8.circle", 9: "9.circle", 10: "0.circle", 11: "arrow.right", 12: "speaker.wave.2", 13: "bell", 14: "lightbulb", 15: "cloud", 16: "birthday.cake",
                 17: "exclamationmark.triangle", 18: "flask", 19: "camera.macro", 20: "eyeglasses", 21: "number", 22: "graduationcap", 23: "heart", 24: "megaphone", 25: "bubble.left", 26: "paperclip", 27: "play.fill", 28: "rectangle.on.rectangle", 29: "star", 30: "sun.max", 31: "sunglasses", 32: "target", 33: "timer", 34: "video", 35: "xmark.circle"]
        for i in 0..<26 { m[36 + i] = "\(String(UnicodeScalar(UInt8(97 + i)))).circle" }
        return m
    }()

    // MARK: Macros. Definitions follow the schema; how slides refer to them was checked on real files.
    public static func macros(_ d: Data, media: (ProMedia) -> MediaItem?) throws -> Converted<MacroSpec> {
        let doc = try WireMessage(data: d)
        var out = Converted<MacroSpec>(), collection: [String: String] = [:]
        for c in doc.messages(3) { for i in c.messages(3) { collection[id(i.message(1)).uppercased()] = c.string(2) } }
        for m in doc.messages(2) + doc.messages(3).flatMap({ $0.messages(4) }) {
            var s = MacroSpec(name: m.string(2) ?? "Macro")
            let own = id(m.message(1)); if !own.isEmpty { s.id = own }
            guard !out.items.contains(where: { $0.id == s.id }) else { continue }
            if let c = color(m.message(3)) { s.color = c }
            s.symbol = macroSymbols[m.int(6) ?? 0] ?? "square.stack.3d.up"; s.collection = collection[s.id.uppercased()] ?? "Default"
            for a in m.messages(4).map(ProAction.init(raw:)) {
                let c = commands(a, media: media)
                if c.isEmpty { out.notes.append("Macro “\(s.name)”: the action “\(actionName(a))” has no counterpart in Amvon.") }
                s.commands += c
            }
            if m.bool(5) { out.notes.append("Macro “\(s.name)” runs when ProPresenter starts. Amvon does not start macros by itself.") }
            out.items.append(s)
        }
        return out
    }
    static func actionName(_ a: ProAction) -> String {
        let names = [1: "Stage layout", 2: "Media", 3: "Timer", 4: "Device command", 5: "Clear", 6: "Prop", 7: "Mask", 8: "Message", 11: "Slide", 14: "Presentation", 18: "Look", 19: "Audio input", 20: "Audio playlist", 21: "Media playlist", 22: "Slide destination", 23: "Macro", 24: "Clear group"]
        return a.name.isEmpty ? names[a.typeCode] ?? "type \(a.typeCode)" : a.name
    }
    static func commands(_ a: ProAction, media: (ProMedia) -> MediaItem?) -> [Command] {
        guard a.isEnabled else { return [] }
        let r = a.raw
        func target(_ path: Int...) -> UUID? { path.reduce(r as WireMessage?) { $0?.message($1) }.flatMap { UUID(uuidString: id($0.message(1))) } }
        switch a.typeCode {
        case 1: return a.stageAssignments.compactMap { s in UUID(uuidString: s.screenID).flatMap { x in UUID(uuidString: s.layoutID).map { .stageLayout(screen: x, layout: $0) } } }
        case 2: return a.media.flatMap(media).map { [$0.kind == .audio ? .audio($0) : .media($0)] } ?? []
        case 3:
            guard let t = target(25, 4) else { return [] }
            switch r.message(25)?.int(2) ?? 0 { case 0: return [.timer(t, .start)]; case 1: return [.timer(t, .stop)]; case 2: return [.timer(t, .reset)]; case 3: return [.timer(t, .reset), .timer(t, .start)]; case 4: return [.timer(t, .stop), .timer(t, .reset)]; default: return [] }
        case 4:
            guard let m = r.at(32, 5) else { return [] }
            let channel = UInt8(clamping: m.int(2) ?? 0) & 0x0F
            return [.midi([(m.int(1) ?? 0) == 0 ? 0x90 | channel : 0x80 | channel, UInt8(clamping: m.int(3) ?? 0) & 0x7F, UInt8(clamping: m.int(4) ?? 0) & 0x7F])]
        case 5:
            guard let c = r.message(26) else { return [] }
            if c.int(4) == 1 { return [.clear(.announcements)] }
            return (c.int(2) ?? 0) == 0 ? [.clearAll] : layer(c.int(2)!).map { [.clear($0)] } ?? []
        case 6: return target(28, 3).map { [.prop($0, on: true)] } ?? []
        case 8:
            guard let m = target(30, 1) else { return [] }
            var tokens: [String: String] = [:]
            for t in r.message(30)?.messages(3) ?? [] { if let n = t.string(5), let v = t.message(2)?.string(1) { tokens[n] = v } }
            return [.message(m, tokens: tokens)]
        case 18: return target(37, 1).map { [.look($0)] } ?? []
        case 23: return a.macro.map { [.macro(id: $0.id, name: $0.name)] } ?? []
        case 24: return target(41, 1).map { [.clearGroup($0)] } ?? []
        default: return []
        }
    }

    // MARK: Screens and Looks
    public struct Screens { public var screens: [ScreenSpec] = [], looks: [LookSpec] = [], liveLook: UUID?, notes: [String] = [] }
    /// `theme` turns the stored path and slide identifier of a theme into a reference to our copy.
    public static func screens(_ w: WireMessage, theme: (_ path: String, _ slideID: String) -> ThemeReference?) -> Screens {
        var out = Screens()
        for s in w.messages(1) {
            var n = ScreenSpec(name: s.string(1) ?? "Screen", isStage: s.int(2) == 2)
            n.id = uuid(s.message(7))
            if s.bool(8), let c = color(s.message(6)) { n.background = c }
            var parts: [WireMessage] = []
            if let a = s.message(3) { parts = a.messages(1) }
            else if let a = s.message(4) { parts = a.messages(1); n.arrangement = .grid(rows: max(a.int(2) ?? 1, 1), columns: max(a.int(3) ?? 1, 1)) } // by schema
            else if let a = s.message(5) { parts = a.messages(2); n.arrangement = .edgeBlend(overlap: 0.1); out.notes.append("Screen “\(n.name)” joins projectors. The width of the overlap has to be set again in Amvon.") }
            if let size = parts.first?.at(4, 2), let w = size.double(1), let h = size.double(2), w > 0, h > 0 { n.size = ProSize(w, h) }
            n.outputs = parts.map { p in
                var t = OutputTarget()
                let o = p.message(14), name = o?.string(1) ?? p.string(2) ?? ""
                switch o?.int(8) ?? 0 { case 1: t.kind = .display(id: 0, name: name); case 3: t.kind = .ndi(name: name); case 4: t.kind = .syphon(name: name); case 5: t.kind = .window
                case 2: out.notes.append("Screen “\(n.name)” goes out through the video card “\(name)”. Choose an output for it in Amvon.")
                default: break }
                if let u = p.message(8), n.arrangement == .single { t.frame = ProRect(u.message(1)?.double(1) ?? 0, u.message(1)?.double(2) ?? 0, u.message(2)?.double(1) ?? 1, u.message(2)?.double(2) ?? 1) }
                if p.bool(7) { out.notes.append("Corner correction of screen “\(n.name)” is not carried over; set it again in Amvon.") }
                if let c = p.message(16), (1...5).contains(where: { (c.double($0) ?? 0) != 0 }) { out.notes.append("Colour correction of screen “\(n.name)” is not carried over; set it again in Amvon.") }
                return t
            }
            if n.outputs.isEmpty { n.outputs = [OutputTarget()] }
            out.screens.append(n)
        }
        for m in w.messages(6) { // by schema: which layout each stage screen shows
            if let i = out.screens.firstIndex(where: { $0.id.uuidString.caseInsensitiveCompare(id(m.at(1, 1))) == .orderedSame }) { out.screens[i].stageLayout = UUID(uuidString: id(m.at(2, 1))) }
        }
        func look(_ l: WireMessage) -> LookSpec {
            var n = LookSpec(name: l.string(2) ?? "Look")
            n.id = uuid(l.message(1)); n.transition = Transition(.dissolve, duration: l.double(5) ?? 0)
            for s in l.messages(3) {
                var x = LookSpec.Screen(); x.layers = [.audio]
                for (field, layer) in [(3, OutputLayer.videoInput), (4, .media), (7, .slide), (9, .announcements), (10, .props), (11, .messages)] where s.bool(field) { x.layers.insert(layer) }
                if let m = s.message(8), let u = UUID(uuidString: id(m)) { x.mask = u; x.layers.insert(.mask) }
                if let path = s.message(5)?.string(1) {
                    x.theme = theme(path, id(s.message(6)))
                    if x.theme == nil { out.notes.append("Look “\(n.name)” uses a theme that was not found, so that screen shows songs in their own style.") }
                }
                n.screens[uuid(s.message(1))] = x
            }
            return n
        }
        out.looks = w.messages(2).map(look)
        if let l = w.message(3) {
            var live = look(l)
            let origin = UUID(uuidString: id(l.message(4)))
            if let i = out.looks.firstIndex(where: { $0.id == origin && $0.screens == live.screens }) { out.liveLook = out.looks[i].id; out.looks.insert(out.looks.remove(at: i), at: 0) } else {
                // Changed since it was picked from the list: kept as a look of its own, first, because the first one is used at start.
                if out.looks.contains(where: { $0.name == live.name }) { live.name += " (in use)" }
                out.looks.insert(live, at: 0); out.liveLook = live.id
            }
        }
        return out
    }

    // MARK: Playlists
    public struct PlaylistEntry: Equatable { public var item: PlaylistItem; public var sourcePath: String? }
    public struct PlaylistTree { public var name: String, folder: String?, id: UUID, items: [PlaylistEntry] }
    /// Order and folders are kept; `folder` joins nested folder names with “/”.
    public static func playlists(_ d: Data) throws -> Converted<PlaylistTree> {
        var out = Converted<PlaylistTree>()
        func walk(_ p: WireMessage, _ path: [String]) {
            let name = p.string(2) ?? "Playlist"
            if let children = p.message(12) { for c in children.messages(1) { walk(c, path + (p.int(3) == 4 || path.isEmpty && p.int(3) == nil ? [] : [name])) }; if !p.has(13) { return } }
            for c in p.messages(9) { walk(c, path + [name]) }
            guard p.int(3) != 4, p.int(3) != 2 else { return }
            if p.has(14) || p.int(3) == 3 { out.notes.append("Playlist “\(name)” follows a folder on disk. Only the items it had were copied.") }
            let announced = (p.message(13)?.messages(1) ?? []).filter { $0.message(4)?.int(3) == 1 }.count
            if announced > 0 { out.notes.append("Playlist “\(name)”: \(plural(announced, "presentation")) \(announced == 1 ? "is" : "are") set to play on the announcements layer in ProPresenter. Amvon playlists do not store this.") }
            var t = PlaylistTree(name: name, folder: path.isEmpty ? nil : path.joined(separator: "/"), id: uuid(p.message(1)), items: [])
            for i in p.message(13)?.messages(1) ?? [] { if let e = entry(i, name, &out.notes) { t.items.append(e) } }
            out.items.append(t)
        }
        if let root = try WireMessage(data: d).message(3) {
            for c in root.message(12)?.messages(1) ?? [] { walk(c, []) }
            for c in root.messages(9) { walk(c, []) }
        }
        return out
    }
    private static func entry(_ i: WireMessage, _ playlist: String, _ notes: inout [String]) -> PlaylistEntry? {
        let name = i.string(2) ?? ""
        func make(_ c: PlaylistItem.Content, _ source: String? = nil) -> PlaylistEntry { var n = PlaylistItem(name: name, content: c); n.id = uuid(i.message(1)); return PlaylistEntry(item: n, sourcePath: source) }
        if let h = i.message(3) {
            if h.has(2) { notes.append("Playlist “\(playlist)”: the actions on the header “\(name)” were left out.") }
            return make(.header(color(h.message(1)) ?? ProColor(0.5, 0.5, 0.5)))
        }
        if let p = i.message(4) {
            let path = filePath(p.message(1)) ?? ""
            return make(.presentation(path: path, arrangement: p.message(2)?.string(1)), path)
        }
        if let c = i.message(5) {
            guard let m = c.messages(10).map(ProAction.init(raw:)).compactMap(\.media).first, let path = filePath(m.raw.message(2)) else { notes.append("Playlist “\(playlist)”: “\(name)” is neither a presentation nor a media file."); return nil }
            return make(.media(path: path), path)
        }
        if i.has(6) || i.has(8) { return i.at(6, 2).flatMap { entry($0, playlist, &notes) } ?? i.at(8, 1).flatMap { entry($0, playlist, &notes) } ?? make(.placeholder) }
        notes.append("Playlist “\(playlist)”: “\(name)” is of an unknown kind.")
        return nil
    }
    static func filePath(_ u: WireMessage?) -> String? { u?.string(1).flatMap { URL(string: $0)?.path ?? $0 } ?? u?.string(2) }

    public static func mediaPlaylists(_ d: Data, audio: Bool) throws -> Converted<MediaPlaylist> {
        var out = Converted<MediaPlaylist>()
        func walk(_ p: WireMessage, _ path: [String]) {
            let name = p.string(2) ?? "Media", here = path + [name]
            for c in (p.message(12)?.messages(1) ?? []) + p.messages(9) { walk(c, here) }
            guard p.int(3) != 2, p.int(3) != 4 else { return }
            var list = MediaPlaylist(name: name, isAudio: audio)
            list.folder = path.isEmpty ? nil : path.joined(separator: "/")
            list.id = uuid(p.message(1))
            var effects = 0
            for i in p.message(13)?.messages(1) ?? [] {
                guard let action = i.message(5)?.messages(10).map(ProAction.init(raw:)).first(where: { $0.media != nil }), let item = mediaItem(action, name: i.string(2)) else { out.notes.append("“\(i.string(2) ?? "An item")” in “\(list.name)” is not a file (for example a camera or a stream)."); continue }
                var own = item; own.id = uuid(i.message(1))
                if (action.media?.raw.at(5, 1) ?? action.media?.raw.at(6, 1))?.messages(12).contains(where: { $0.bool(2) }) == true { effects += 1 }
                list.items.append(own)
            }
            if effects > 0 { out.notes.append("“\(list.name)”: the effects of \(plural(effects, "file")) were left out, because their strength is measured differently.") }
            out.items.append(list)
        }
        if let root = try WireMessage(data: d).message(3) { for c in (root.message(12)?.messages(1) ?? []) + root.messages(9) { walk(c, []) } }
        return out
    }
    public static func mediaItem(_ a: ProAction, name: String?) -> MediaItem? {
        guard let m = a.media, let u = m.url, u.isFileURL else { return nil }
        let kind: MediaItem.Kind
        switch m.content { case .audio: kind = .audio; case .video: kind = .video; case .image: kind = .image; case .unknown: return nil }
        var i = MediaItem(name: name ?? u.deletingPathExtension().lastPathComponent, path: u.path, kind: kind)
        let r = m.raw
        if let d = r.at(5, 1) ?? r.at(6, 1) { i.scaling = switch d.int(1) ?? 0 { case 1: .fill; case 2: .stretch; default: d.bool(16) ? .fitWithBlur : .fit } }
        if let t = r.at(6, 3) ?? r.at(4, 2) {
            i.playback = (t.int(12) ?? 0) == 0 ? .stop : .loop
            i.inPoint = t.double(2) ?? 0
            if let out = t.double(3), let end = t.double(11), out > 0, out < end - 0.01 { i.outPoint = out }
        }
        if let v = (r.at(4, 1) ?? r.at(6, 2))?.double(1) { i.volume = min(max(v, 0), 1) }
        i.isForeground = a.raw.message(20)?.int(10) == 1
        var o = MediaOptions()
        if let d = r.at(5, 1) ?? r.at(6, 1) { o.flipHorizontal = d.bool(3); o.flipVertical = d.bool(4) }
        if let v = r.at(6, 4), v.bool(5) { o.softLoop = v.double(6) ?? 0 }
        if let t = r.at(6, 3) ?? r.at(4, 2) {
            if t.int(12) == 2, let n = t.int(14), n > 0 { o.loopCount = n }
            if t.bool(9), let f = t.double(7) { o.fadeIn = f }
            if t.bool(10), let f = t.double(8) { o.fadeOut = f }
        }
        o.markers = (a.raw.message(20)?.messages(12) ?? []).compactMap { m in m.double(2).map { var x = MediaMarker(time: $0, name: m.string(4) ?? ""); x.id = uuid(m.message(1)); return x } }.sorted { $0.time < $1.time }
        i.settings = o
        return i
    }

    /// Macros that slides call: every identifier with the names stored next to it, most frequent first.
    public static func macroUses(_ p: ProPresentation, into uses: inout [String: [String: Int]]) {
        for c in p.cues { for a in c.actions { if let m = a.macro, a.typeCode == 23, !m.id.isEmpty { uses[m.id.uppercased(), default: [:]][m.name, default: 0] += 1 } } }
    }
}
