import Foundation
import Combine
import ProFormat

public struct LiveSlide: Equatable { public var document: URL?; public var cueID: String; public var slide: ProSlide; public var groupName: String; public var index: Int; public var total: Int; public var next: ProSlide?; public var stamp = UUID()
    /// On-click builds that have already run. Changing it does not make a new slide.
    public var buildStep = 0
    /// The words are fitted into the style of the screen: verses are longer than the lines of a song.
    public var fits = false
    /// The same for `next`.
    public var nextFits = false
    public init(document: URL?, cueID: String, slide: ProSlide, groupName: String = "", index: Int = 0, total: Int = 1, next: ProSlide? = nil) {
        self.document = document; self.cueID = cueID; self.slide = slide; self.groupName = groupName; self.index = index; self.total = total; self.next = next } }
/// A timer shown over the slides by itself. Its slide is tied to that timer already, so only `timerText` changes while it runs.
public struct LiveTimer: Equatable, Identifiable { public var id: UUID; public var slide: ProSlide; public var transition: Transition
    public init(id: UUID, slide: ProSlide, transition: Transition = Transition()) { self.id = id; self.slide = slide; self.transition = transition } }
public struct LiveMedia: Equatable { public var item: MediaItem; public var stamp = UUID(); public init(_ item: MediaItem) { self.item = item } }

/// What is on air right now. Outputs, previews and stage screens only observe this.
@MainActor public final class LiveState: ObservableObject {
    @Published public var slide: LiveSlide?
    @Published public var announcement: LiveSlide?
    /// The picture or video that belongs to the announcements. It lies right under their slide and leaves with it, so the background of the main slides goes on undisturbed.
    @Published public var announcementMedia: LiveMedia?
    @Published public var media: LiveMedia?
    @Published public var audio: LiveMedia?
    @Published public var videoInput: UUID?
    @Published public var props: [UUID] = []
    @Published public var shownTimer: LiveTimer?
    /// How Bible verses look on every screen: boxes “Verse” and “Reference”. Nil: they follow the style of each screen.
    @Published public var scriptureLook: ProSlide?
    @Published public var lookID: UUID?
    /// The live Look with changes that were not saved to its preset. Counts only while `lookID` points at that preset.
    @Published public var editedLook: LookSpec?
    @Published public var audienceEnabled = false
    @Published public var stageEnabled = false
    @Published public var slideTransition = Transition()
    @Published public var mediaTransition = Transition(.dissolve, duration: 1)
    /// Display strings published by their owners: timer id → text, plus countdowns and timecode.
    @Published public var timerText: [UUID: String] = [:]
    /// The seconds behind `timerText`, for texts with a time format of their own: whole ones, or tenths while something on air shows them.
    @Published public var timerSeconds: [UUID: Double] = [:]
    /// Colour a timer asks for near its end or past it. No entry means the text keeps its own colour.
    @Published public var timerColor: [UUID: ProColor] = [:]
    @Published public var videoRemaining: Double?
    @Published public var audioRemaining: Double?
    @Published public var timecode = ""
    @Published public var isRecording = false
    public init() {}
    public func isActive(_ l: OutputLayer) -> Bool {
        switch l { case .mask: false; case .timers: shownTimer != nil; case .props: !props.isEmpty; case .announcements: announcement != nil || announcementMedia != nil
        case .slide: slide != nil; case .media: media != nil; case .videoInput: videoInput != nil; case .audio: audio != nil }
    }
    public func clear(_ l: OutputLayer) {
        switch l { case .mask: break; case .timers: shownTimer = nil; case .props: props = []; case .announcements: announcement = nil; announcementMedia = nil
        case .slide: slide = nil; case .media: media = nil; case .videoInput: videoInput = nil; case .audio: audio = nil }
    }
}

/// Runs commands. Core handles the ones that only change LiveState; modules add handlers for the rest.
@MainActor public final class CommandCenter {
    public typealias Handler = (Command) -> Bool
    private var handlers: [Handler] = []
    private var depth = 0
    unowned let context: AppContext
    init(_ c: AppContext) { context = c }
    public func register(_ h: @escaping Handler) { handlers.append(h) }
    /// True while a media command comes from a slide of the announcements: its picture then goes to their layer.
    public private(set) var isAnnouncing = false
    public func announcing<T>(_ f: () -> T) -> T { let was = isAnnouncing; isAnnouncing = true; defer { isAnnouncing = was }; return f() }
    /// Observers see every command that was run, for example to record a timeline.
    public let performed = PassthroughSubject<Command, Never>()

    @discardableResult public func run(_ command: Command) -> Bool {
        guard depth < 16 else { return false } // macros may call macros
        depth += 1; defer { depth -= 1 }
        performed.send(command)
        for h in handlers where h(command) { return true }
        let live = context.live, ws = context.workspace
        switch command {
        case .clear(let l): live.clear(l)
        case .clearAll: OutputLayer.allCases.forEach(live.clear)
        case .clearGroup(let id): ws.clearGroups.items.first { $0.id == id }?.layers.forEach(live.clear)
        case .look(let id): live.lookID = id
        case .macro(let id, let name):
            guard let m = ws.macros.items.first(where: { $0.id.caseInsensitiveCompare(id) == .orderedSame }) ?? ws.macros.items.first(where: { $0.name == name }) else { return false }
            m.commands.forEach { run($0) }
        case .prop(let id, let on): live.props.removeAll { $0 == id }; if on { live.props.append(id) }
        case .media(let m): if isAnnouncing { live.announcementMedia = LiveMedia(m) } else { live.media = LiveMedia(m) }
        case .audio(let m): live.audio = LiveMedia(m)
        case .videoInput(let id): live.videoInput = id
        case .stageLayout(let screen, let layout):
            guard let i = ws.screens.items.firstIndex(where: { $0.id == screen }) else { return false }
            ws.screens.items[i].stageLayout = layout
        case .slide(let path, let cue):
            // Playlists, macros and timelines name the file; it may have moved to another library since.
            guard let d = try? context.documents.document(context.locate(presentation: path) ?? URL(fileURLWithPath: path)) else { return false }
            return show(cue: cue, in: d)
        case .nextSlide: return step(1)
        case .previousSlide: return step(-1)
        case .timer, .showTimer, .adjustTimer, .timeline, .record, .midi, .playlist, .message, .hideMessage, .stageMessage: return false
        }
        return true
    }
    /// Puts a slide on air and runs its other actions. `position` picks one occurrence when an arrangement repeats a group.
    /// The presentation says which layer its slides go to; `asAnnouncement` decides otherwise for this once.
    @discardableResult public func show(cue id: String, in doc: PresentationDocument, position: Int? = nil, asAnnouncement: Bool? = nil) -> Bool {
        let announces = asAnnouncement ?? doc.content.isAnnouncement
        let seq = doc.sequence()
        guard let i = position.flatMap({ seq.indices.contains($0) && seq[$0].cue.id == id ? $0 : nil }) ?? seq.firstIndex(where: { $0.cue.id == id }) else { return false }
        let cue = seq[i].cue
        guard cue.isEnabled else { return false }
        // Macros first, so a slide's own action of the same kind wins. Clears next, so they do not undo what the slide starts.
        let actions = cue.actions.filter(\.isEnabled)
        for a in actions where a.kind == .timer { a.addMissingTimer(to: context.workspace) }
        func rank(_ a: ProAction) -> Int { switch a.kind { case .macro: 0; case .clear, .clearGroup: 1; default: 2 } }
        for r in 0...2 { for a in actions where rank(a) == r { for c in a.commands(in: context) {
            if announces, case .media = c { announcing { _ = run(c) } } else { run(c) }
        } } }
        if var slide = cue.slide {
            // A slide without its own transition uses the presentation's.
            if !ProAction.setsTransition(slide.raw.message(5)), let t = doc.content.raw.message(18), ProAction.setsTransition(t) { slide.raw.set(5, message: t) }
            let after = seq[(i + 1)...].first { $0.cue.isEnabled }?.cue, next = after?.slide
            var l = LiveSlide(document: doc.url, cueID: cue.id, slide: slide, groupName: seq[i].group.name, index: i, total: seq.count, next: next)
            l.fits = doc.content.isScripture(cue); l.nextFits = after.map(doc.content.isScripture) ?? false
            if announces { context.live.announcement = l } else { context.live.slide = l }
        }
        context.didShow.send((doc, cue))
        return true
    }
    private func step(_ d: Int) -> Bool {
        if let doc = context.live.slide?.document.flatMap({ try? context.documents.document($0) }) { return step(d, in: doc, asAnnouncement: false) }
        return context.documents.current.map { step(d, in: $0, asAnnouncement: $0.content.isAnnouncement) } ?? false
    }
    /// The next or previous slide of `doc` on one of the two layers of slides, counted from the one that is there. False at the end.
    @discardableResult public func step(_ d: Int, in doc: PresentationDocument, asAnnouncement: Bool) -> Bool {
        let seq = doc.sequence(), on = asAnnouncement ? context.live.announcement : context.live.slide
        var i = on?.document == doc.url ? on!.index + d : (d > 0 ? 0 : seq.count - 1)
        while seq.indices.contains(i), !seq[i].cue.isEnabled { i += d }
        // Only the main slides lead on through a playlist by themselves.
        guard seq.indices.contains(i) else { if !asAnnouncement { context.reachedEnd.send(d) }; return false }
        return show(cue: seq[i].cue.id, in: doc, position: i, asAnnouncement: asAnnouncement)
    }
}
