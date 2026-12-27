import Foundation
import Combine
import ProFormat

public struct LiveSlide: Equatable { public var document: URL?; public var cueID: String; public var slide: ProSlide; public var groupName: String; public var index: Int; public var total: Int; public var next: ProSlide?; public var stamp = UUID()
    public init(document: URL?, cueID: String, slide: ProSlide, groupName: String = "", index: Int = 0, total: Int = 1, next: ProSlide? = nil) {
        self.document = document; self.cueID = cueID; self.slide = slide; self.groupName = groupName; self.index = index; self.total = total; self.next = next } }
public struct LiveMessage: Equatable, Identifiable { public var id: UUID; public var tokens: [String: String]
    public init(id: UUID, tokens: [String: String] = [:]) { self.id = id; self.tokens = tokens } }
public struct LiveMedia: Equatable { public var item: MediaItem; public var stamp = UUID(); public init(_ item: MediaItem) { self.item = item } }

/// What is on air right now. Outputs, previews and stage screens only observe this.
@MainActor public final class LiveState: ObservableObject {
    @Published public var slide: LiveSlide?
    @Published public var announcement: LiveSlide?
    @Published public var media: LiveMedia?
    @Published public var audio: LiveMedia?
    @Published public var videoInput: UUID?
    @Published public var props: [UUID] = []
    @Published public var messages: [LiveMessage] = []
    @Published public var stageMessage = ""
    @Published public var lookID: UUID?
    @Published public var audienceEnabled = false
    @Published public var stageEnabled = false
    @Published public var slideTransition = Transition()
    @Published public var mediaTransition = Transition(.dissolve, duration: 1)
    /// Display strings published by their owners: timer id → text, plus countdowns and timecode.
    @Published public var timerText: [UUID: String] = [:]
    /// Colour a timer asks for near its end or past it. No entry means the text keeps its own colour.
    @Published public var timerColor: [UUID: ProColor] = [:]
    @Published public var videoRemaining: Double?
    @Published public var audioRemaining: Double?
    @Published public var timecode = ""
    @Published public var isRecording = false
    public init() {}
    public func isActive(_ l: OutputLayer) -> Bool {
        switch l { case .mask: false; case .messages: !messages.isEmpty; case .props: !props.isEmpty; case .announcements: announcement != nil
        case .slide: slide != nil; case .media: media != nil; case .videoInput: videoInput != nil; case .audio: audio != nil }
    }
    public func clear(_ l: OutputLayer) {
        switch l { case .mask: break; case .messages: messages = []; case .props: props = []; case .announcements: announcement = nil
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
        case .message(let id, let tokens): live.messages.removeAll { $0.id == id }; live.messages.append(LiveMessage(id: id, tokens: tokens))
        case .hideMessage(let id): live.messages.removeAll { $0.id == id }
        case .prop(let id, let on): live.props.removeAll { $0 == id }; if on { live.props.append(id) }
        case .media(let m): live.media = LiveMedia(m)
        case .audio(let m): live.audio = LiveMedia(m)
        case .videoInput(let id): live.videoInput = id
        case .stageMessage(let s): live.stageMessage = s
        case .stageLayout(let screen, let layout):
            guard let i = ws.screens.items.firstIndex(where: { $0.id == screen }) else { return false }
            ws.screens.items[i].stageLayout = layout
        case .slide(let path, let cue):
            guard let d = try? context.documents.document(URL(fileURLWithPath: path)) else { return false }
            return show(cue: cue, in: d)
        case .nextSlide: return step(1)
        case .previousSlide: return step(-1)
        case .timer, .timeline, .record, .midi: return false
        }
        return true
    }
    /// Puts a slide on air and runs its other actions. `position` picks one occurrence when an arrangement repeats a group.
    @discardableResult public func show(cue id: String, in doc: PresentationDocument, position: Int? = nil, asAnnouncement: Bool = false) -> Bool {
        let seq = doc.content.sequence()
        guard let i = position.flatMap({ seq.indices.contains($0) && seq[$0].cue.id == id ? $0 : nil }) ?? seq.firstIndex(where: { $0.cue.id == id }) else { return false }
        let cue = seq[i].cue
        guard cue.isEnabled else { return false }
        // Macros first, so a slide's own action of the same kind wins.
        for a in cue.actions where a.isEnabled { if let m = a.macro, a.kind == .macro { run(.macro(id: m.id, name: m.name)) } }
        for a in cue.actions where a.isEnabled {
            if let m = a.media, let item = context.mediaItem(m) { run(item.kind == .audio ? .audio(item) : .media(item)) }
            if a.kind == .stage {
                for s in a.stageAssignments {
                    if let screen = context.workspace.screens.items.first(where: { $0.isStage && $0.name == s.screenName }), let layout = context.workspace.stageLayouts.items.first(where: { $0.name == s.layoutName }) {
                        run(.stageLayout(screen: screen.id, layout: layout.id))
                    }
                }
            }
        }
        if let slide = cue.slide {
            let next = seq[(i + 1)...].first { $0.cue.isEnabled }?.cue.slide
            let l = LiveSlide(document: doc.url, cueID: cue.id, slide: slide, groupName: seq[i].group.name, index: i, total: seq.count, next: next)
            if asAnnouncement { context.live.announcement = l } else { context.live.slide = l }
        }
        context.didShow.send((doc, cue))
        return true
    }
    private func step(_ d: Int) -> Bool {
        guard let doc = context.live.slide?.document.flatMap({ try? context.documents.document($0) }) ?? context.documents.current else { return false }
        let seq = doc.content.sequence()
        var i = context.live.slide?.document == doc.url ? context.live.slide!.index + d : (d > 0 ? 0 : seq.count - 1)
        while seq.indices.contains(i), !seq[i].cue.isEnabled { i += d }
        guard seq.indices.contains(i) else { context.reachedEnd.send(d); return false }
        return show(cue: seq[i].cue.id, in: doc, position: i)
    }
}
