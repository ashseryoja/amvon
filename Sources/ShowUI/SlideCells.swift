import AppKit
import Core
import ProFormat
import Render
import SwiftUI
import UniformTypeIdentifiers

/// What decides how a cell looks. Cells redraw only when one of these changes.
struct CellState: Equatable {
    var selected: Bool, live: Bool, announced: Bool, typed: Bool, mark: DropMark?
    /// On the screen, on either layer.
    var onAir: Bool { live || announced }
}

/// Number, name, label and signs under a slide.
struct SlideCaption: View, Equatable {
    let entry: SlideEntry, facts: SlideFacts?, state: CellState
    var body: some View {
        let i = entry.info
        HStack(spacing: DS.Space.s) {
            Text("\(entry.position + 1)").font(DS.caption.monospacedDigit()).foregroundStyle(state.onAir ? DS.live : DS.ink3)
            if entry.opensGroup, !entry.group.name.isEmpty { Text(entry.group.name).font(DS.caption).foregroundStyle(DS.ink2).lineLimit(1) }
            if let l = i.label { Chip(l.text, color: l.color?.ui).lineLimit(1).layoutPriority(1) }
            Spacer(minLength: 0)
            SlideSigns(info: i, facts: facts)
            if let k = i.hotKey ?? (entry.opensGroup ? entry.group.key : nil) { KeyBadge(key: k) }
        }.frame(height: 20)
    }
}
/// Small signs: what the slide starts, and what needs attention.
struct SlideSigns: View {
    let info: SlideInfo, facts: SlideFacts?
    var body: some View {
        HStack(spacing: 5) {
            if let f = facts, f.overflows { sign("text.badge.xmark", "The text does not fit and will be cut off", DS.warn) }
            if let f = facts, !f.missing.isEmpty { sign("questionmark.folder", "File not found: \(f.missing.joined(separator: ", "))", DS.warn) }
            let shown = grouped
            ForEach(shown.prefix(4), id: \.symbol) { b in sign(b.symbol, b.title, b.on ? DS.ink3 : DS.ink4) }
            if shown.count > 4 { Text("+\(shown.count - 4)").font(DS.caption).foregroundStyle(DS.ink3) }
            if info.transition != nil { sign("square.on.square.dashed", "Own transition: \(info.transition!.text)", DS.ink3) }
            if let a = info.advance { HStack(spacing: 2) { Image(systemName: a.target == .first ? "repeat" : "forward.end"); Text("\(a.seconds.formatted(.number.precision(.fractionLength(0...1))))") }.font(DS.caption).foregroundStyle(DS.ink3).help(a.target == .first ? "Starts again after \(a.seconds.formatted()) s" : "Next slide after \(a.seconds.formatted()) s") }
        }
    }
    private var grouped: [(symbol: String, title: String, on: Bool)] {
        var out: [(symbol: String, title: String, on: Bool)] = []
        for b in info.badges { if let i = out.firstIndex(where: { $0.symbol == b.symbol }) { out[i].title += "\n" + b.title; out[i].on = out[i].on || b.isEnabled } else { out.append((b.symbol, b.title + (b.isEnabled ? "" : " (off)"), b.isEnabled)) } }
        return out
    }
    private func sign(_ s: String, _ t: String, _ c: Color) -> some View { Image(systemName: s).font(DS.caption).foregroundStyle(c).help(t).accessibilityLabel(t) }
}

struct SlideCell: View, Equatable {
    let entry: SlideEntry, facts: SlideFacts?, state: CellState, theme: ThemeLook?, options: ShowOptions, find: MediaFinder
    /// The last one in its row: the colour of the group stops here and goes on below.
    var endsRow = false
    static func == (a: Self, b: Self) -> Bool {
        a.entry == b.entry && a.endsRow == b.endsRow && a.facts == b.facts && a.state == b.state && a.theme?.hash == b.theme?.hash && a.options.size == b.options.size && a.options.showsMedia == b.options.showsMedia && a.options.style == b.options.style
    }
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.s) {
            Group { if options.style == .text { words } else { Thumb(info: entry.info, theme: theme, backdrop: options.showsMedia, width: options.size, find: find, replaced: facts?.files.replaced ?? 0) } }
                .opacity(entry.info.isEnabled ? 1 : 0.32)
                .dsCard(selected: state.selected, live: state.onAir)
                // Words begin at the top left, so in the text view the sign moves out of their way.
                .overlay(alignment: options.style == .text ? .bottomTrailing : .topLeading) {
                    HStack(spacing: 0) {
                        if state.live { CornerTag("dot.radiowaves.left.and.right", DS.live) }; if state.announced { CornerTag("megaphone.fill", DS.live) }
                        if !entry.info.isEnabled { CornerTag("eye.slash", DS.pressed) }
                    }
                }
                .overlay { if state.typed { RoundedRectangle(cornerRadius: DS.Radius.m, style: .continuous).strokeBorder(DS.line3, lineWidth: 2) } }
                .overlay { if state.mark == .onto(entry.id) { RoundedRectangle(cornerRadius: DS.Radius.m, style: .continuous).fill(DS.pressed) } }
            // One thread of colour runs under all slides of a group.
            GroupThread(color: entry.group.color?.ui ?? DS.ink4, opens: entry.opensGroup, closes: entry.closesGroup, endsRow: endsRow)
            SlideCaption(entry: entry, facts: facts, state: state)
        }
        .overlay(alignment: state.mark == .after(entry.id) ? .trailing : .leading) {
            if state.mark == .before(entry.id) || state.mark == .after(entry.id) { DropLine(vertical: true).padding(.bottom, 26).offset(x: state.mark == .after(entry.id) ? 8.5 : -8.5) }
        }
        .contentShape(.rect)
        .slideAccessibility(entry, facts, state)
    }
    private var words: some View {
        Text(facts?.text ?? " ").font(DS.text(14)).foregroundStyle(facts?.text.isEmpty == false ? DS.ink : DS.ink4).lineSpacing(2).multilineTextAlignment(.leading).lineLimit(7)
            .frame(maxWidth: .infinity, minHeight: 96, maxHeight: .infinity, alignment: .topLeading).padding(DS.Space.l)
    }
}
/// A small sign in the corner of a slide.
struct CornerTag: View {
    let symbol: String, color: Color
    init(_ symbol: String, _ color: Color) { self.symbol = symbol; self.color = color }
    var body: some View {
        Image(systemName: symbol).font(DS.text(9, .bold)).foregroundStyle(DS.ink).frame(width: 20, height: 16)
            .background(color, in: .capsule).padding(DS.Space.s).accessibilityHidden(true)
    }
}
struct GroupThread: View {
    let color: Color, opens: Bool, closes: Bool, endsRow: Bool
    var body: some View {
        let height = 3.0, start = opens ? height / 2 : 0, end = closes ? height / 2 : 0
        UnevenRoundedRectangle(topLeadingRadius: start, bottomLeadingRadius: start, bottomTrailingRadius: end, topTrailingRadius: end)
            .fill(color).frame(height: height).padding(.trailing, closes || endsRow ? 0 : -ShowView.gap)
    }
}
extension View {
    func slideAccessibility(_ e: SlideEntry, _ f: SlideFacts?, _ s: CellState) -> some View {
        accessibilityElement(children: .ignore)
            .accessibilityLabel("Slide \(e.position + 1), \(e.group.name)\(e.info.label.map { ", \($0.text)" } ?? "")\(f.map { ", \($0.text)" } ?? "")")
            .accessibilityValue([s.live ? "On air" : nil, s.announced ? "On air as an announcement" : nil, e.info.isEnabled ? nil : "Disabled", f?.overflows == true ? "Text does not fit" : nil].compactMap { $0 }.joined(separator: ", "))
            .accessibilityAddTraits(s.selected ? [.isButton, .isSelected] : .isButton)
    }
}
struct SlideRow: View, Equatable {
    let entry: SlideEntry, facts: SlideFacts?, state: CellState, theme: ThemeLook?, options: ShowOptions, find: MediaFinder
    static func == (a: Self, b: Self) -> Bool { a.entry == b.entry && a.facts == b.facts && a.state == b.state && a.theme?.hash == b.theme?.hash && a.options.showsMedia == b.options.showsMedia && a.options.size == b.options.size }
    static func height(_ o: ShowOptions) -> Double { min(max(o.size * 0.3, 40), 110) }
    /// Where the picture starts: after the margin, the number and the colour of the group.
    static let lead = DS.Space.l * 3 + 26 + 3
    var body: some View {
        let i = entry.info, height = Self.height(options)
        HStack(spacing: DS.Space.l) {
            Text("\(entry.position + 1)").font(DS.caption.monospacedDigit()).foregroundStyle(state.onAir ? DS.live : DS.ink3).frame(width: 26, alignment: .trailing)
            Capsule().fill(entry.group.color?.ui ?? DS.ink4).frame(width: 3).padding(.vertical, -1)
            Thumb(info: i, theme: theme, backdrop: options.showsMedia, width: height * 16 / 9, find: find, replaced: facts?.files.replaced ?? 0).frame(height: height).clipShape(.rect(cornerRadius: DS.Radius.s, style: .continuous))
                .overlay { RoundedRectangle(cornerRadius: DS.Radius.s, style: .continuous).strokeBorder(state.onAir ? DS.live : DS.line, lineWidth: state.onAir ? 2 : 1) }
            VStack(alignment: .leading, spacing: 3) {
                if entry.opensGroup { Text(entry.group.name).font(DS.caption).foregroundStyle(DS.ink3) }
                Text(facts?.text.isEmpty == false ? facts!.text.replacingOccurrences(of: "\n", with: " / ") : "No text").foregroundStyle(facts?.text.isEmpty == false ? DS.ink : DS.ink4).lineLimit(2)
            }.frame(maxWidth: .infinity, alignment: .leading)
            if let l = i.label { Chip(l.text, color: l.color?.ui) }
            SlideSigns(info: i, facts: facts)
            Group { if let k = i.hotKey ?? (entry.opensGroup ? entry.group.key : nil) { KeyBadge(key: k) } }.frame(width: 24)
        }
        .opacity(i.isEnabled ? 1 : 0.4).padding(.horizontal, DS.Space.l).padding(.vertical, 5)
        .background(state.mark == .onto(entry.id) ? DS.pressed : state.selected ? DS.selected : state.onAir ? DS.live.opacity(0.14) : .clear, in: .rect(cornerRadius: DS.Radius.m, style: .continuous))
        .overlay(alignment: state.mark == .after(entry.id) ? .bottom : .top) { if state.mark == .before(entry.id) || state.mark == .after(entry.id) { DropLine(vertical: false) } }
        .overlay(alignment: .trailing) { if !i.isEnabled { Image(systemName: "eye.slash").foregroundStyle(DS.ink3).padding(.trailing, 44) } }
        .contentShape(.rect).slideAccessibility(entry, facts, state)
    }
}

// MARK: Drag and drop
enum DropTypes {
    static let slides = UTType(importedAs: DragKind.slides), command = UTType(importedAs: DragKind.command), media = UTType(importedAs: DragKind.mediaItem)
    /// A playlist or its entries on their way inside the sidebar.
    static let row = UTType(importedAs: "app.amvon.row")
    /// Files and media, from other panels and from Finder.
    static let files: [UTType] = [.fileURL, media]
    static let slideTargets: [UTType] = [slides, command, media, .fileURL]
    /// Reads whatever another module or Finder dropped, then calls back on the main thread.
    @MainActor static func load(_ providers: [NSItemProvider], _ done: @escaping @MainActor (_ urls: [URL], _ media: [MediaItem], _ commands: [Command]) -> Void) {
        let box = Loaded(), group = DispatchGroup()
        for (n, p) in providers.enumerated() {
            if p.hasItemConformingToTypeIdentifier(DragKind.mediaItem) { group.enter(); _ = p.loadDataRepresentation(forTypeIdentifier: DragKind.mediaItem) { d, _ in box.add(n, media: d.flatMap { try? JSONDecoder().decode(MediaItem.self, from: $0) }); group.leave() } }
            else if p.hasItemConformingToTypeIdentifier(DragKind.command) { group.enter(); _ = p.loadDataRepresentation(forTypeIdentifier: DragKind.command) { d, _ in box.add(n, command: d.flatMap { try? JSONDecoder().decode(Command.self, from: $0) }); group.leave() } }
            else if p.hasItemConformingToTypeIdentifier(UTType.fileURL.identifier) { group.enter(); _ = p.loadObject(ofClass: URL.self) { u, _ in box.add(n, url: u); group.leave() } }
        }
        group.notify(queue: .main) { MainActor.assumeIsolated { done(box.urls.sorted { $0.0 < $1.0 }.map(\.1), box.media.sorted { $0.0 < $1.0 }.map(\.1), box.commands.sorted { $0.0 < $1.0 }.map(\.1)) } }
    }
    private final class Loaded: @unchecked Sendable {
        private let lock = NSLock(); var urls: [(Int, URL)] = [], media: [(Int, MediaItem)] = [], commands: [(Int, Command)] = []
        func add(_ n: Int, url: URL? = nil, media m: MediaItem? = nil, command: Command? = nil) { lock.withLock { if let url { urls.append((n, url)) }; if let m { media.append((n, m)) }; if let command { commands.append((n, command)) } } }
    }
}
/// Drops on a slide: slides go before or after it, media and commands onto it.
struct SlideDrop: DropDelegate {
    let model: ShowModel, id: String, length: Double, vertical: Bool
    private func mark(_ i: DropInfo) -> DropMark {
        guard i.hasItemsConforming(to: [DropTypes.slides]) else { return .onto(id) }
        return DropMark(DropPlace(at: i.location, in: CGSize(width: length, height: length), sideways: !vertical), id)
    }
    func validateDrop(info: DropInfo) -> Bool { info.hasItemsConforming(to: DropTypes.slideTargets) }
    func dropEntered(info: DropInfo) { model.mark = mark(info) }
    func dropUpdated(info: DropInfo) -> DropProposal? {
        let m = mark(info); if model.mark != m { model.mark = m }
        if case .onto = m { return DropProposal(operation: .copy) }
        return DropProposal(operation: NSEvent.modifierFlags.contains(.option) ? .copy : .move)
    }
    func dropExited(info: DropInfo) { DispatchQueue.main.async { [model, id] in if model.mark?.row == id { model.mark = nil } } }
    func performDrop(info: DropInfo) -> Bool {
        let m = mark(info); model.mark = nil
        if case .onto = m {
            DropTypes.load(info.itemProviders(for: DropTypes.slideTargets)) { [model, id] urls, media, commands in
                model.attach(media + urls.compactMap { model.context.mediaItem(adding: $0) }, to: id)
                if let cue = model.entry(id)?.cueID { model.add(commands.compactMap { ProAction($0, in: model.context) }, [cue]) }
            }
            return true
        }
        let ids = model.dragged; model.dragged = []
        guard !ids.isEmpty else { return false }
        model.drop(ids, at: m, copying: NSEvent.modifierFlags.contains(.option))
        return true
    }
}
/// Drops beside all slides: below the last row they go to the end, in the margins to the slide they passed last.
struct BoardDrop: DropDelegate {
    let model: ShowModel, bottom: () -> Double
    private func mark(_ i: DropInfo) -> DropMark? { i.location.y > bottom() ? model.entries.last.map { .after($0.id) } : model.lastMark }
    func validateDrop(info: DropInfo) -> Bool { info.hasItemsConforming(to: [DropTypes.slides]) && !model.dragged.isEmpty }
    func dropUpdated(info: DropInfo) -> DropProposal? {
        let m = mark(info); if model.mark != m { model.mark = m }
        return DropProposal(operation: NSEvent.modifierFlags.contains(.option) ? .copy : .move)
    }
    func dropExited(info: DropInfo) { model.mark = nil }
    func performDrop(info: DropInfo) -> Bool {
        let m = mark(info), ids = model.dragged; model.mark = nil; model.dragged = []
        guard let m, !ids.isEmpty else { return false }
        model.drop(ids, at: m, copying: NSEvent.modifierFlags.contains(.option)); return true
    }
}
