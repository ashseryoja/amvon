import AppKit
import Combine
import Core
import ProFormat
import Render
import SwiftUI

/// State of the main view: what is open, what is selected, what is on air, and everything the operator can do with slides.
@MainActor final class ShowModel: ObservableObject {
    let context: AppContext
    let store: Store<ShowOptions>
    private(set) lazy var library = LibraryModel(self)
    @Published private(set) var document: PresentationDocument?
    @Published private(set) var entries: [SlideEntry] = []
    @Published private(set) var facts: [String: SlideFacts] = [:]
    @Published private(set) var theme: ThemeLook?
    /// The look of Bible verses, if they have one of their own. It takes the place of the theme.
    @Published private(set) var verses: ThemeLook?
    func theme(for i: SlideInfo) -> ThemeLook? { i.fits ? verses ?? theme : theme }
    @Published private(set) var liveID: String?
    @Published private(set) var announcedID: String?
    /// The presentation on the announcements layer, open or not.
    @Published private(set) var announcedURL: URL?
    /// The presentation on air when it is not the one being looked at.
    @Published private(set) var liveElsewhere: URL?
    @Published private(set) var problem: Error?
    @Published private var rows = RowSelection() { didSet { if rows.ids != oldValue.ids { publishSelection() } } }
    var selection: Set<String> { get { rows.ids } set { rows.ids = newValue } }
    /// Where the operator clicked last. Delete works there, and only there.
    enum Side { case slides, sidebar }
    var side = Side.slides
    /// A slide number on its way: typed digits, shown until Return.
    @Published var typed = ""
    /// Where a drop would land.
    @Published var mark: DropMark? { didSet { if let mark { lastMark = mark } } }
    /// The last such place, for a drop beside all slides.
    private(set) var lastMark: DropMark?
    /// The slide whose words are about to be fixed in the small window. It says where it is, and that ends it.
    @Published var quick: Quick?
    /// Every request is one of its own, also when it follows the last one for the same slide at once.
    struct Quick: Equatable { let id: String; let turn = UUID() }
    @Published var sheet: Sheet?
    @Published var showsArrangements = false
    let reveal = PassthroughSubject<String, Never>()
    let findMedia: MediaFinder
    var dragged: Set<String> = [] { didSet { lastMark = nil } }
    weak var window: NSWindow?
    private var infos: [String: SlideInfo] = [:]
    private var factKeys: [String: Int] = [:]
    private var bag: Set<AnyCancellable> = [], docBag: Set<AnyCancellable> = [], liveBag: Set<AnyCancellable> = []
    private var work: Task<Void, Never>?

    init(_ c: AppContext) {
        context = c
        store = c.workspace.list("show", defaults: [ShowOptions()])
        if store.items.isEmpty { store.items = [ShowOptions()] }
        findMedia = c.mediaFinder
        c.live.slideTransition = options.transition
        store.objectWillChange.sink { [weak self] _ in self?.objectWillChange.send() }.store(in: &bag)
        c.documents.$current.sink { [weak self] d in self?.open(d) }.store(in: &bag)
        c.live.$slide.map { $0.map { [$0.stamp.uuidString, $0.cueID, "\($0.index)", $0.document?.path ?? ""] } }.removeDuplicates().receive(on: RunLoop.main).sink { [weak self] _ in self?.followLive() }.store(in: &bag)
        c.live.$announcement.map { $0.map { [$0.stamp.uuidString, "\($0.index)", $0.document?.path ?? ""] } }.removeDuplicates().receive(on: RunLoop.main).sink { [weak self] _ in self?.followLive() }.store(in: &bag)
        Publishers.Merge4(c.live.$lookID.map { _ in () }, c.live.$editedLook.map { _ in () }, c.workspace.looks.$items.map { _ in () }, c.workspace.screens.$items.map { _ in () })
            .debounce(for: .milliseconds(30), scheduler: RunLoop.main).sink { [weak self] in self?.refreshTheme() }.store(in: &bag)
        c.live.$scriptureLook.dropFirst().debounce(for: .milliseconds(200), scheduler: RunLoop.main).sink { [weak self] _ in self?.refreshTheme() }.store(in: &bag)
        // The editor leaves behind the slide it was on. The value is read when it has arrived, so that an old one never undoes a new click.
        c.documents.$selectedCues.dropFirst().receive(on: RunLoop.main).sink { [weak self] _ in self?.takeSelection() }.store(in: &bag)
        c.workspace.groupColors.objectWillChange.receive(on: RunLoop.main).sink { [weak self] _ in self?.rebuild() }.store(in: &bag)
        NotificationCenter.default.publisher(for: NSApplication.didBecomeActiveNotification).sink { [weak self] _ in MainActor.assumeIsolated { self?.lookAtFiles() } }.store(in: &bag)
        refreshTheme()
    }

    var options: ShowOptions {
        get { store.items.first ?? ShowOptions() }
        set {
            let old = options
            guard newValue != old else { return }
            store.items = [newValue]
            if newValue.transition != old.transition { context.live.slideTransition = newValue.transition }
            if newValue.usesTheme != old.usesTheme || newValue.previewScreen != old.previewScreen { refreshTheme() }
        }
    }
    func binding<T>(_ path: WritableKeyPath<ShowOptions, T>) -> Binding<T> { Binding { self.options[keyPath: path] } set: { self.options[keyPath: path] = $0 } }

    // MARK: Following the document
    private func open(_ d: PresentationDocument?) {
        guard d !== document else { return }
        docBag = []; document = d; infos = [:]; facts = [:]; factKeys = [:]; rows = RowSelection(); typed = ""; mark = nil; quick = nil; problem = nil
        guard let d else { entries = []; followLive(); return }
        // Published values arrive before they are stored, so read the document on the next turn.
        Publishers.Merge(d.$content.dropFirst().map { _ in () }, d.$arrangement.dropFirst().map { _ in () }).receive(on: RunLoop.main).sink { [weak self] in self?.rebuild() }.store(in: &docBag)
        d.$lastError.receive(on: RunLoop.main).sink { [weak self] in self?.problem = $0 }.store(in: &docBag)
        rebuild()
        // The place where the operator will most likely go on.
        if let id = currentID { select(id) }
    }
    /// The slides of the open presentation go to the announcements layer.
    var announces: Bool { document?.content.isAnnouncement ?? false }
    /// The slide on air on the layer this presentation belongs to.
    var currentID: String? { announces ? announcedID ?? liveID : liveID ?? announcedID }
    func rebuild() {
        guard let d = document else { return }
        entries = Self.entries(d.content, arrangement: d.arrangement, keys: groupKeys, cache: &infos)
        let ids = Set(entries.map(\.id))
        var left = rows; left.keep(ids); if left != rows { rows = left }
        library.follow(d); followLive(); collectFacts()
    }
    /// Keys of the workspace's groups, for groups without a key of their own.
    private var groupKeys: [String: String] { Dictionary(context.workspace.groupColors.items.compactMap { g in g.key.map { (g.name, $0.uppercased()) } }, uniquingKeysWith: { a, _ in a }) }
    static func entries(_ p: ProPresentation, arrangement: String?, keys: [String: String] = [:], cache: inout [String: SlideInfo]) -> [SlideEntry] {
        let cues = Dictionary(p.cues.map { ($0.id.key, $0) }, uniquingKeysWith: { a, _ in a })
        var out: [SlideEntry] = [], seen: [String: Int] = [:], fresh: [String: SlideInfo] = [:]
        for (n, g) in p.runningGroups(arrangement: arrangement).enumerated() {
            let list = g.cueIDs.compactMap { cues[$0.key] }, tag = SlideEntry.Group(id: g.id, name: g.name, color: g.color, key: g.hotKey.flatMap(ProKey.name) ?? keys[g.name], occurrence: n, count: list.count)
            for (i, c) in list.enumerated() {
                let k = c.id.key, info = fresh[k] ?? cache[k].flatMap { $0.cue == c ? $0 : nil } ?? SlideInfo(c, fits: p.isScripture(c))
                fresh[k] = info; let turn = seen[k, default: 0]; seen[k] = turn + 1
                out.append(SlideEntry(id: turn == 0 ? k : "\(k)#\(turn)", position: out.count, group: tag, indexInGroup: i, info: info))
            }
        }
        cache = fresh
        return out
    }
    /// While another program was in front, files may have been replaced, moved away or brought back.
    func lookAtFiles() {
        let list = infos.values.filter { !$0.media.isEmpty }, find = findMedia
        guard !list.isEmpty else { return }
        Task { [weak self] in
            let now = await Task.detached(priority: .utility) { list.map { ($0.cue.id.key, $0.hash, SlideWork.files($0, find)) } }.value
            guard let self else { return }
            var next = facts
            for (k, h, f) in now where infos[k]?.hash == h { next[k]?.files = f }
            if next != facts { facts = next }
        }
    }
    private func collectFacts() {
        func key(_ i: SlideInfo) -> Int { i.hash &* 31 &+ (theme(for: i)?.hash ?? 0) }
        let todo = infos.values.filter { factKeys[$0.cue.id.key] != key($0) }
        guard !todo.isEmpty else { return }
        work?.cancel()
        let find = findMedia, order = Dictionary(entries.map { ($0.cueID.key, $0.position) }, uniquingKeysWith: min)
        let list = todo.sorted { order[$0.cue.id.key, default: 0] < order[$1.cue.id.key, default: 0] }.map { (info: $0, look: theme(for: $0), key: key($0)) }
        work = Task { [weak self] in
            for part in stride(from: 0, to: list.count, by: 40).map({ Array(list[$0..<min($0 + 40, list.count)]) }) {
                let done = await Task.detached(priority: .utility) { part.map { ($0.info.cue.id.key, $0.info.hash, $0.key, SlideWork.facts($0.info, theme: $0.look, find: find)) } }.value
                guard !Task.isCancelled, let self else { return }
                var next = self.facts
                for (k, h, key, f) in done where self.infos[k]?.hash == h { next[k] = f; self.factKeys[k] = key }
                if next != self.facts { self.facts = next }
            }
        }
    }
    func refreshTheme() {
        let ref = options.usesTheme ? previewScreen.map { context.look.screen($0).theme } ?? nil : nil
        let new = context.workspace.themeSlide(ref).map(ThemeLook.init)
        // Bible verses may have a look of their own, on every screen.
        var own = options.usesTheme ? context.live.scriptureLook.map(ThemeLook.init) : nil; own?.isScripture = true
        if new != theme || own != verses { if new != theme { theme = new }; if own != verses { verses = own }; collectFacts() }
    }
    /// The audience screen whose picture and theme the operator looks at.
    var previewScreen: UUID? {
        let all = context.workspace.screens.items.filter { !$0.isStage }
        return (all.first { $0.id == options.previewScreen } ?? all.first)?.id
    }

    // MARK: Following what is on air
    private func followLive() {
        let live = context.live, here = document?.url
        func place(_ s: LiveSlide?) -> String? {
            guard let s, let here, s.document == here else { return nil }
            if entries.indices.contains(s.index), entries[s.index].cueID.key == s.cueID.key { return entries[s.index].id }
            return entries.filter { $0.cueID.key == s.cueID.key }.min { abs($0.position - s.index) < abs($1.position - s.index) }?.id
        }
        let before = currentID, a = place(live.slide), b = place(live.announcement), other = live.slide?.document.flatMap { $0 == here ? nil : $0 }
        if a != liveID { liveID = a; if let a { reveal.send(a) } }
        if b != announcedID { announcedID = b; if announces, let b { reveal.send(b) } }
        // Who sees the shown slide selected goes on from there: with Shift, with Return, in the editor. Another choice of the operator's stays.
        rows.follow(before, to: currentID)
        if other != liveElsewhere { liveElsewhere = other }
        if live.announcement?.document != announcedURL { announcedURL = live.announcement?.document }
        watch(Set([live.slide?.document, live.announcement?.document].compactMap { $0 }))
    }
    private var watched: Set<URL> = []
    /// Keeps the slides on air right while their presentation is edited: the number, the neighbours and, if wanted, the picture.
    private func watch(_ urls: Set<URL>) {
        guard watched != urls else { return }
        let docs = urls.compactMap(context.documents.opened)
        watched = Set(docs.map(\.url)); liveBag = []
        for d in docs { Publishers.Merge(d.$content.dropFirst().map { _ in () }, d.$arrangement.dropFirst().map { _ in () }).receive(on: RunLoop.main).sink { [weak self, weak d] in if let d { self?.reconcile(d) } }.store(in: &liveBag) }
    }
    func reconcile(_ d: PresentationDocument) { reconcile(d, \.slide); reconcile(d, \.announcement) }
    private func reconcile(_ d: PresentationDocument, _ layer: ReferenceWritableKeyPath<LiveState, LiveSlide?>) {
        guard var s = context.live[keyPath: layer], s.document == d.url else { return }
        let seq = d.sequence()
        guard let i = seq.indices.filter({ seq[$0].cue.id.key == s.cueID.key }).min(by: { abs($0 - s.index) < abs($1 - s.index) }) else { return }
        let old = s
        s.index = i; s.total = seq.count; s.groupName = seq[i].group.name; let after = seq[(i + 1)...].first { $0.cue.isEnabled }?.cue; s.next = after?.slide; s.nextFits = after.map(d.content.isScripture) ?? false
        if options.updatesLive, var new = seq[i].cue.slide {
            // What is on air may carry the presentation's transition; that alone is no change.
            new.raw.set(5, message: s.slide.raw.message(5))
            if new != s.slide { new.raw.set(5, message: Self.cut); s.slide = new; s.stamp = UUID() }
        }
        if s != old { context.live[keyPath: layer] = s }
    }
    private static let cut: WireMessage = { var s = ProSlide(size: ProSize(16, 9)); s.transition = Core.Transition(.cut, duration: 0); return s.raw.message(5) ?? WireMessage() }()

    // MARK: Showing
    /// The slide goes to the layer its presentation belongs to; `asAnnouncement` decides otherwise for this once.
    @discardableResult func show(_ e: SlideEntry, asAnnouncement: Bool? = nil) -> Bool {
        guard let d = document, e.info.isEnabled else { NSSound.beep(); return false }
        let own = d.content.isAnnouncement, asAnnouncement = asAnnouncement ?? own
        side = .slides; library.runner.noteShown(announced: asAnnouncement)
        // Recorders of timelines and macros listen to commands, and a click is one.
        if asAnnouncement == own { context.commands.performed.send(.slide(presentation: d.url.path, cue: e.cueID)) }
        return context.commands.show(cue: e.cueID, in: d, position: e.position, asAnnouncement: asAnnouncement)
    }
    func showSelected(asAnnouncement: Bool? = nil) {
        guard let e = entries.first(where: { selection.contains($0.id) }) ?? entries.first(where: \.info.isEnabled) else { return }
        show(e, asAnnouncement: asAnnouncement)
    }
    /// Space and arrows. They follow the operator: a newly opened presentation starts, instead of the old one going on.
    func step(_ d: Int) {
        typed = ""
        guard let doc = document, !library.runner.isBetweenPresentations else { step(live: d); return }
        if doc.content.isAnnouncement { if context.live.announcement?.document == doc.url { library.runner.step(announcement: doc, d); return } }
        else if context.live.slide?.document == doc.url { step(live: d); return }
        guard d > 0 else { return }
        let start = selection.count == 1 ? entries.firstIndex { selection.contains($0.id) } ?? 0 : 0
        if let e = entries[min(start, entries.count)...].first(where: \.info.isEnabled) { select(e.id); show(e) } else { step(live: d) }
    }
    private func step(live d: Int) { context.commands.run(d > 0 ? .nextSlide : .previousSlide) }
    /// A letter or digit key: slides with that key first, then groups, each time the next one after the current place.
    @discardableResult func press(_ key: String) -> Bool {
        let now = entries.first { $0.id == currentID }?.position ?? -1
        func next(_ list: [SlideEntry]) -> SlideEntry? { list.first { $0.position > now } ?? list.first }
        let slides = entries.filter { $0.info.hotKey == key && $0.info.isEnabled }
        let current = entries.first { $0.id == currentID }?.group.occurrence
        let groups = entries.filter { $0.group.key == key && $0.info.isEnabled }
        let starts = Dictionary(grouping: groups, by: \.group.occurrence).values.compactMap { $0.min { $0.position < $1.position } }.sorted { $0.position < $1.position }
        guard let e = next(slides) ?? starts.first(where: { $0.group.occurrence > (current ?? -1) }) ?? starts.first else { return false }
        typed = ""; select(e.id); show(e); return true
    }
    func type(_ digit: String) { typed = typed.count < 4 ? typed + digit : digit }
    func commitNumber() {
        defer { typed = "" }
        guard let n = Int(typed), entries.indices.contains(n - 1) else { NSSound.beep(); return }
        select(entries[n - 1].id); show(entries[n - 1])
    }

    // MARK: Selecting
    func entry(_ id: String) -> SlideEntry? { entries.first { $0.id == id } }
    func select(_ id: String) { rows.select(id); reveal.send(id) }
    func click(_ id: String, _ m: NSEvent.ModifierFlags, count: Int = 1) {
        takeKeys(); typed = ""; side = .slides
        guard let e = entry(id), rows.click(id, in: entries.map(\.id), m) else { return }
        if count == (options.clickShows ? 1 : 2) { show(e) }
    }
    func selectGroup(_ e: SlideEntry) { side = .slides; rows.select(Set(entries.filter { $0.group.occurrence == e.group.occurrence }.map(\.id)), from: e.id) }
    func selectAll() { side = .slides; selection = Set(entries.map(\.id)) }
    weak var responder: NSView?
    /// Gives the keyboard back to the slides, for example after a search.
    func takeKeys() { if let r = responder, let w = r.window, w === window { w.makeFirstResponder(r) } }
    /// False while text is being typed or another mode is in front.
    var hasFocus: Bool { context.ui.mode == "show" && !(window?.firstResponder is NSText) && !(NSApp?.keyWindow?.firstResponder is NSText) }
    /// Opens the small window over a slide in which its words are fixed: the given slide, the first selected one or the one on air. Nothing is shown on a screen by this.
    func quickEdit(_ id: String? = nil) {
        guard context.ui.mode == "show", context.quickEdit != nil, let e = id.flatMap(entry) ?? entries.first(where: { selection.contains($0.id) }) ?? currentID.flatMap(entry), canQuickEdit(e) else { NSSound.beep(); return }
        select(e.id); quick = Quick(id: e.id)
    }
    func canQuickEdit(_ e: SlideEntry) -> Bool { context.quickEdit != nil && e.info.slide?.wordBoxes.isEmpty == false }
    /// The slide stands still at `place` on the screen.
    func openQuickEdit(_ e: SlideEntry, at place: CGRect, within room: CGRect, in w: NSWindow) {
        guard quick?.id == e.id, let d = document else { return }
        // A cell of words is lower than the picture of its slide, which then would stick out of the list at its end.
        var place = place; if place.height <= room.height { place.origin.y = min(max(place.minY, room.minY), room.maxY - place.height) }
        quick = nil; context.quickEdit?(e.cueID, d, place, room, w)
    }
    /// Slides a menu or command acts on: the selection when it holds the clicked slide, otherwise only that slide.
    func targets(_ id: String? = nil) -> Set<String> {
        let ids: Set<String> = id.map { selection.contains($0) ? selection : [$0] } ?? selection
        return Set(entries.filter { ids.contains($0.id) }.map(\.cueID))
    }
    private func publishSelection() { let ids = targets(); if ids != context.documents.selectedCues { context.documents.selectedCues = ids } }
    private func takeSelection() {
        let ids = context.documents.selectedCues, keys = Set(ids.map(\.key))
        if ids != targets(), entries.contains(where: { keys.contains($0.cueID.key) }) { selectCues(Array(ids)) }
    }
    /// The slide to look at when the slides come into view.
    var place: String? { entries.first { selection.contains($0.id) }?.id ?? currentID }
    /// Selects slides by cue, after a change that made or moved them.
    func selectCues(_ ids: [String]) {
        rebuild()
        let keys = Set(ids.map(\.key))
        var seen: Set<String> = []
        let new = entries.filter { keys.contains($0.cueID.key) && seen.insert($0.cueID.key).inserted }.map(\.id)
        side = .slides; rows.select(Set(new), from: new.first)
        if let a = new.first { reveal.send(a) }
    }

    // MARK: Changing the running order
    func edit(_ name: String, _ f: (inout ProPresentation) -> Void) { document?.edit(name, f) }
    private var lastSelected: String? { entries.last { selection.contains($0.id) }?.cueID }

    func addSlide(after id: String? = nil) {
        guard let d = document else { return }
        let near = id.flatMap(entry)?.cueID ?? lastSelected ?? entries.first { $0.id == currentID }?.cueID ?? entries.last?.cueID
        var cue = ProCue.blank(size: options.slideSize); cue.slide = .empty(like: near.flatMap(d.content.cue)?.slide, size: options.slideSize); cue = cue.copy()
        edit("Add slide") { p in let s = p.spot(after: near); p.insertSlides([cue], at: s) }
        selectCues([cue.id])
    }
    func delete(_ ids: Set<String>) {
        guard !ids.isEmpty else { return }
        let first = entries.first { ids.contains($0.cueID) }?.position ?? 0
        edit(ids.count == 1 ? "Delete slide" : "Delete slides") { $0.deleteSlides(ids) }
        rebuild()
        if !entries.isEmpty { select(entries[min(first, entries.count - 1)].id) }
    }
    func duplicate(_ ids: Set<String>) {
        var made: [String] = []
        edit(ids.count == 1 ? "Duplicate slide" : "Duplicate slides") { made = $0.duplicateSlides(ids) }
        if !made.isEmpty { selectCues(made) }
    }
    func copy(_ ids: Set<String>, to board: NSPasteboard = .general) { document.flatMap { SlideClip(ids, from: $0.content) }?.write(to: board) }
    func cut(_ ids: Set<String>, to board: NSPasteboard = .general) { copy(ids, to: board); delete(ids) }
    func canPaste(_ board: NSPasteboard = .general) -> Bool { document != nil && SlideClip.isOn(board) }
    func paste(after id: String? = nil, from board: NSPasteboard = .general) {
        guard let clip = SlideClip.read(board) else { return }
        let near = id.flatMap(entry)?.cueID ?? lastSelected ?? entries.last?.cueID; var made: [String] = []
        edit(clip.count == 1 ? "Paste slide" : "Paste slides") { made = $0.paste(clip, after: near) }
        if !made.isEmpty { selectCues(made) }
    }
    /// Behind the last slide, for a presentation chosen in a list.
    func pasteAtEnd(from board: NSPasteboard = .general) { paste(after: entries.last?.id, from: board) }
    /// Drops dragged slides next to another one. Complete groups dropped at the edge of a group stay groups.
    func drop(_ ids: Set<String>, at mark: DropMark, copying: Bool) {
        guard let d = document else { return }
        if case .onto = mark { return }
        guard let t = entry(mark.row) else { return }
        let after = mark == .after(mark.row)
        let picked = entries.filter { ids.contains($0.id) }, cues = d.content.ordered(Set(picked.map(\.cueID)))
        guard !cues.isEmpty else { return }
        let byGroup = Dictionary(grouping: picked, by: \.group.occurrence)
        let whole = byGroup.values.allSatisfy { $0.count == $0[0].group.count } && !byGroup.keys.contains(t.group.occurrence)
        let edge = after ? t.closesGroup : t.opensGroup
        if whole, edge, !copying {
            let runs = byGroup.keys.sorted(), to = t.group.occurrence + (after ? 1 : 0)
            edit("Move group") { p in
                if let a = p.arrangement(d.arrangement ?? p.selectedArrangementID) {
                    // Entries that point at a group no longer in the file are not shown, so count only the others.
                    let real = a.groupIDs.indices.filter { p.groupIndex(a.groupIDs[$0]) != nil }
                    p.changeArrangement(a.id) { $0.move(IndexSet(runs.compactMap { real.indices.contains($0) ? real[$0] : nil }), before: real.indices.contains(to) ? real[to] : a.groupIDs.count) }
                }
                else { p.moveGroups(runs.compactMap { p.groups.indices.contains($0) ? p.groups[$0].id : nil }, to: to) }
            }
        } else if copying {
            guard let clip = SlideClip(Set(cues), from: d.content) else { return }
            var made: [String] = []
            edit("Copy slides") { p in
                let new = clip.parts.flatMap(\.cues).compactMap { try? WireMessage(data: $0) }.map { ProCue(raw: $0).copy() }
                p.insertSlides(new, at: Spot(groupID: t.group.id, index: t.indexInGroup + (after ? 1 : 0))); made = new.map(\.id)
            }
            selectCues(made); return
        } else {
            edit(cues.count == 1 ? "Move slide" : "Move slides") { p in
                let list = p.groups.first { $0.id == t.group.id }?.cueIDs ?? [], i = list.firstIndex { $0.key == t.cueID.key } ?? t.indexInGroup
                p.moveSlides(cues, to: Spot(groupID: t.group.id, index: i + (after ? 1 : 0)))
            }
        }
        selectCues(cues)
    }

    // MARK: Changing slides
    func setEnabled(_ on: Bool, _ ids: Set<String>) { edit(on ? "Enable slides" : "Disable slides") { $0.change(ids) { $0.isEnabled = on } } }
    func toggleEnabled(_ ids: Set<String>) { setEnabled(!entries.contains { ids.contains($0.cueID) && $0.info.isEnabled }, ids) }
    func setLabel(_ l: ProLabel?, _ ids: Set<String>) { edit("Change label") { $0.change(ids) { $0.label = l } } }
    func setHotKey(_ k: Int?, _ ids: Set<String>) { edit("Change hot key") { $0.change(ids) { $0.hotKey = k } } }
    func setTransition(_ t: Core.Transition?, _ ids: Set<String>) { edit("Change transition") { $0.change(ids) { c in guard var s = c.slide else { return }; s.transition = t; c.slide = s } } }
    func assign(_ ids: Set<String>, to kind: NamedColor) { let list = document?.content.ordered(ids) ?? []; edit("Change group") { $0.assign(ids, to: kind) }; selectCues(list) }
    /// The slide and all that follow it: a song is grouped from the top down, each choice reaching to the end until the next one. In an arrangement only to the end of the slide's group, because the groups behind it may play earlier as well.
    func following(_ id: String) -> Set<String> {
        guard let e = entry(id) else { return [] }
        return Set(entries[e.position...].filter { arrangementID == nil || $0.group.occurrence == e.group.occurrence }.map(\.cueID))
    }
    /// Only the first slide stays selected, so that the next click on a slide further down starts anew.
    func assign(from id: String, to kind: NamedColor) {
        guard let cue = entry(id)?.cueID else { return }
        let ids = following(id); edit("Change group") { $0.assign(ids, to: kind) }; selectCues([cue])
    }
    /// Seconds on each slide, for some slides or for all; with `loop` the last slide leads back to the first.
    func setAdvance(_ seconds: Double?, _ ids: Set<String>?, loop: Bool) {
        let last = entries.last { $0.info.isEnabled }?.cueID
        edit("Change auto-advance") { p in
            p.change(ids ?? Set(p.cues.map(\.id))) { $0.advance = seconds.map { ProAdvance(.next, after: $0) } }
            guard let last else { return }
            if let s = seconds, loop, ids == nil || ids!.contains(last) { p.change([last]) { $0.advance = ProAdvance(.first, after: s) } }
        }
    }
    func add(_ actions: [ProAction], _ ids: Set<String>) { guard !actions.isEmpty else { return }; edit("Add action") { $0.change(ids) { c in actions.forEach { c.add($0) } } } }
    func add(_ command: Command, _ ids: Set<String>) { if let a = ProAction(command, in: context) { add([a], ids) } else { NSSound.beep() } }
    func removeAction(_ id: String, from cue: String) { edit("Remove action") { $0.change([cue]) { c in c.actions = c.actions.filter { $0.id != id } } } }
    func removeActions(_ ids: Set<String>) { edit("Remove actions") { $0.change(ids) { c in c.actions = c.actions.filter { $0.kind == .slide || $0.kind == .slideDestination } } } }
    func toggleAction(_ id: String, in cue: String) { edit("Switch action") { $0.change([cue]) { c in c.actions = c.actions.map { a in guard a.id == id else { return a }; var b = a; b.isEnabled.toggle(); return b } } } }
    /// The first picture, video or sound of each kind that these slides bring along, with the settings that count: those of the bin, if the file is in it.
    func media(on ids: Set<String>) -> [MediaItem] {
        var out: [MediaItem] = []
        for a in entries.lazy.filter({ ids.contains($0.cueID) }).flatMap(\.info.cue.actions) { if let i = a.mediaItem, !out.contains(where: { $0.kind == i.kind }) { out.append(binItem(i.path) ?? i) } }
        return out
    }
    /// Size and end of the media of one kind on these slides. The bin has the last word on its files, so it changes with them; and so does what is on air.
    func changeMedia(_ kind: MediaItem.Kind, on ids: Set<String>, _ f: @escaping (inout MediaItem) -> Void) {
        var paths: Set<String> = []
        edit("Change media") { $0.change(ids) { c in c.actions = c.actions.map { a in guard var i = a.mediaItem, i.kind == kind else { return a }; paths.insert(i.path); f(&i); var b = a; b.writeMediaChoices(i); return b } } }
        changeBin(paths, along: document?.undo, f)
    }
    private func here(_ path: String) -> String { findMedia(URL(fileURLWithPath: path))?.standardizedFileURL.path ?? path }
    func binItem(_ path: String) -> MediaItem? { let p = here(path); return context.workspace.media.items.lazy.filter { $0.dj == nil }.flatMap(\.items).first { $0.path == path || $0.path == p } }
    /// `along`: the undo of a change this one is part of, so that one ⌘Z takes back both.
    func changeBin(_ paths: Set<String>, along undo: UndoManager? = nil, _ f: (inout MediaItem) -> Void) {
        let all = paths.union(paths.map(here)), store = context.workspace.media
        func change(_ lists: inout [MediaPlaylist]) { for p in lists.indices where lists[p].dj == nil { for i in lists[p].items.indices where all.contains(lists[p].items[i].path) { f(&lists[p].items[i]) } } }
        if let undo { store.edit("Change media", undo, change) } else { store.edit("Change media", context.undo, as: paths.sorted().joined(separator: "|"), change) }
        for layer in [\LiveState.media, \.announcementMedia, \.audio] { if var m = context.live[keyPath: layer], all.contains(m.item.path) { f(&m.item); if m.item != context.live[keyPath: layer]?.item { context.live[keyPath: layer]?.item = m.item } } }
    }
    /// Pictures, videos and sounds. Several files go to the following slides, one each.
    @discardableResult func attach(_ items: [MediaItem], to id: String) -> Bool {
        guard let start = entry(id), !items.isEmpty else { return false }
        var seen: Set<String> = []
        let cues = entries[start.position...].map(\.cueID).filter { seen.insert($0).inserted }
        let pairs = zip(cues, items).map { ($0, ProAction(media: $1, size: ProSize(of: URL(fileURLWithPath: $1.path), $1.kind) ?? options.slideSize)) }
        edit("Attach media") { p in for (c, a) in pairs { p.change([c]) { $0.add(a) } } }
        return true
    }

    // MARK: Arrangements
    var arrangementID: String? { document.flatMap { d in d.content.arrangement(d.arrangement ?? d.content.selectedArrangementID)?.id } }
    func useArrangement(_ id: String?) {
        guard let d = document else { return }
        // A playlist entry keeps its own arrangement; the file is changed only when the presentation was opened by itself.
        if library.setArrangement(id, for: d) { d.arrangement = id ?? "" } else { d.arrangement = nil; edit("Choose arrangement") { $0.selectedArrangementID = id } }
    }
    func newArrangement(_ name: String) { var id = ""; edit("New arrangement") { p in id = p.addArrangement(name) }; if !id.isEmpty { useArrangement(id) } }
    func duplicateArrangement(_ name: String) { guard let a = arrangementID else { return }; var id: String?; edit("Duplicate arrangement") { id = $0.duplicateArrangement(a, name: name) }; if let id { useArrangement(id) } }
    func deleteArrangement() { guard let a = arrangementID else { return }; useArrangement(nil); edit("Delete arrangement") { $0.deleteArrangement(a) }; rebuild() }

    /// Changes the arrangement in use. Positions count the groups as shown.
    func editArrangement(_ name: String, _ f: (inout [String]) -> Void) { if let a = arrangementID { edit(name) { $0.changeArrangement(a, f) } } }
    func removeFromArrangement(_ occurrence: Int) {
        guard let d = document, let a = d.content.arrangement(arrangementID) else { return }
        let real = a.groupIDs.indices.filter { d.content.groupIndex(a.groupIDs[$0]) != nil }
        if real.indices.contains(occurrence) { editArrangement("Remove from arrangement") { $0.remove(at: real[occurrence]) } }
    }

    // MARK: Trouble with the file
    func reloadFromDisk() { do { try document?.reloadFromDisk(); rebuild() } catch { report(error) } }
    /// Writes what is open now to a new file next to the old one, and returns to the version on disk for the old one.
    func saveCopy() {
        guard let d = document else { return }
        do {
            let copy = try library.files.saveCopy(of: d)
            if d.lastError != nil { try? d.reloadFromDisk() }
            context.documents.current = copy; library.refresh()
        } catch { report(error) }
    }
    func report(_ e: Error) { present(.confirm(Confirm(title: "That did not work", text: e.localizedDescription, button: "OK", isAlert: true) {})) }
    func present(_ s: Sheet) { if context.ui.mode != "show" { context.ui.mode = "show" }; DispatchQueue.main.async { self.sheet = s } }
}
