import SwiftUI
import Core
import Render

/// Takes a translation from a website, or compares one with it. Nothing changes until the user confirms.
@MainActor final class SiteModel: ObservableObject {
    enum Step { case address, loading, compared(SiteText, BibleChanges) }
    @Published private(set) var isOpen = false
    @Published private(set) var step = Step.address
    @Published private(set) var progress = Progress("")
    @Published private(set) var problem: String?
    @Published private(set) var isSaving = false
    /// The translation being compared. Nil when a new one is taken.
    @Published private(set) var target: BibleInfo?
    private var task: Task<Void, Never>?
    private let bible: BibleModel // both live as long as the app
    /// Replaced in tests.
    var get: BibleSite.Get?
    init(_ b: BibleModel) { bible = b }
    private var model: InterchangeModel { bible.model }

    func open() { cancel(); target = nil; isOpen = true }
    func check(_ i: BibleInfo) { cancel(); guard i.site != nil else { return }; target = i; isOpen = true; load() }
    func close() { cancel(); isOpen = false }
    /// Back to the address, or out if nothing was asked.
    func cancel() { task?.cancel(); task = nil; step = .address; problem = nil; isSaving = false }

    func load() {
        guard task == nil else { return }
        let typed = target?.site ?? model.options.bibleSite, target = target
        problem = nil
        do {
            let site = try BibleSite(typed, get: get)
            progress = Progress("Looking at \(site.host)"); step = .loading
            task = Task { [weak self] in
                do {
                    let t = try await site.fetch { p in Task { @MainActor in if case .loading = self?.step { self?.progress = p } } }
                    // What is there now, or the text the website was published with.
                    var old = t.published
                    if let target, let l = try await self?.model.shelf.load(target.id).bible { old = l }
                    let base = old, changes = try await offMain { BibleChanges(from: base, to: t.bible) }
                    guard !Task.isCancelled, let self else { return }
                    if let target, changes.isEmpty { model.shelf.noteChecked(target.id) }
                    if target == nil { model.options.bibleSite = typed.trimmingCharacters(in: .whitespacesAndNewlines) }
                    task = nil; step = .compared(t, changes)
                } catch { if !Task.isCancelled { self?.fail(error) } }
            }
        } catch { fail(error) }
    }
    private func fail(_ e: Error) { task = nil; step = .address; problem = e.localizedDescription }
    func confirm() {
        guard case .compared(let t, _) = step, !isSaving else { return }
        isSaving = true
        Task {
            defer { isSaving = false }
            do {
                if let target { try await model.shelf.replace(target.id, with: t.bible); await bible.reload(target.id) }
                else {
                    let site = try BibleSite(model.options.bibleSite)
                    await bible.take(try await model.shelf.add(t.bible, source: site.host, site: site.address.absoluteString).info)
                }
                close()
            } catch { fail(error) }
        }
    }
}

struct BibleSitePage: View {
    @ObservedObject var model: InterchangeModel
    @ObservedObject var site: SiteModel
    @FocusState private var typing: Bool
    var body: some View {
        switch site.step {
        case .address: address
        case .loading: loading
        case .compared(let t, let c): compared(t, c)
        }
    }
    private var address: some View {
        EmptyState("globe", site.target.map { "“\($0.name)” was not compared" } ?? "Get a Bible from a website", hint: site.problem ?? "Amvon reads the text and shows it to you before adding it.") {
            VStack(spacing: DS.Space.l) {
                if site.target == nil { TextField("Address", text: model.bind(\.bibleSite)).dsField().focused($typing).frame(width: 320).onSubmit { site.load() }.accessibilityLabel("Website address") }
                HStack(spacing: DS.Space.m) {
                    Button("Cancel") { site.close() }.buttonStyle(.ds(.outline)).keyboardShortcut(.cancelAction)
                    Button(site.target == nil ? "Get text" : "Try again") { site.load() }.buttonStyle(.ds(.primary)).keyboardShortcut(.defaultAction).disabled(site.target == nil && model.options.bibleSite.trimmingCharacters(in: .whitespaces).isEmpty)
                }
            }
        }.onAppear { typing = true }
    }
    private var loading: some View { ProgressPane(progress: site.progress) { if site.target == nil { site.cancel() } else { site.close() } } }

    private func compared(_ t: SiteText, _ c: BibleChanges) -> some View {
        let isNew = site.target == nil, n = c.verses.count + c.names.count
        return VStack(spacing: 0) {
            PanelHeader(site.target?.name ?? t.bible.name, detail: "\(plural(t.bible.books.count, "book")), \(plural(t.bible.verseCount, "verse"))")
            if n == 0 {
                EmptyState("checkmark", isNew ? "The text is complete" : "Nothing has changed", hint: isNew ? "Readers have not corrected anything on the website." : "Your text is the same as on the website.")
            } else {
                Text(summary(c, isNew: isNew)).font(DS.small).foregroundStyle(DS.ink3).frame(maxWidth: .infinity, alignment: .leading).padding(.horizontal, DS.Space.xl).padding(.bottom, DS.Space.m)
                Hairline()
                ScrollView {
                    LazyVStack(alignment: .leading, spacing: DS.Space.xl) { ForEach(c.names + c.verses) { ChangeRow(change: $0, isNew: isNew) } }.frame(maxWidth: 760, alignment: .leading).padding(DS.Space.xl).frame(maxWidth: .infinity, alignment: .leading)
                }
            }
            Footer {
                if t.ignored > 0 { Text("\(plural(t.ignored, "damaged correction")) left out").font(DS.small).foregroundStyle(DS.ink3) }
                Spacer()
                if isNew || n > 0 {
                    Button("Cancel") { site.close() }.buttonStyle(.ds(.outline)).keyboardShortcut(.cancelAction)
                    Button(isNew ? "Add" : "Replace \(n.formatted())") { site.confirm() }.buttonStyle(.ds(.primary)).keyboardShortcut(isNew ? .defaultAction : nil).disabled(site.isSaving)
                        .help(isNew ? "Add this text to your Bibles" : "Take the text of the website. The old one goes to the Trash")
                } else { Button("Done") { site.close() }.buttonStyle(.ds(.primary)).keyboardShortcut(.defaultAction) }
            }
        }
    }
    private func summary(_ c: BibleChanges, isNew: Bool) -> String {
        let v = c.verses.isEmpty ? nil : "\(plural(c.verses.count, "verse")) in \(plural(c.chapters, "chapter"))", n = c.names.isEmpty ? nil : plural(c.names.count, "book name"), what = [v, n].compactMap { $0 }.joined(separator: " and ")
        return isNew ? "Readers corrected \(what). Anyone can edit the website, so look through the changes." : "Different on the website: \(what). Anyone can edit it, so look through the changes."
    }
}
/// One verse before and after. The words that differ are bright.
private struct ChangeRow: View {
    let change: BibleChanges.Change, isNew: Bool
    var body: some View {
        let d = WordDifference(change.before ?? "", change.after ?? "")
        VStack(alignment: .leading, spacing: DS.Space.s) {
            SectionLabel(change.title)
            line(isNew ? "Published" : "Yours", change.before == nil ? nil : d.before)
            line(isNew ? "Corrected" : "Website", change.after == nil ? nil : d.after)
        }.accessibilityElement(children: .combine)
    }
    private func line(_ name: String, _ parts: (String, String, String)?) -> some View {
        HStack(alignment: .firstTextBaseline, spacing: DS.Space.l) {
            Text(name).foregroundStyle(DS.ink4).lineLimit(1).frame(width: 80, alignment: .leading)
            if let (a, b, c) = parts { (Text(a).foregroundColor(DS.ink3) + Text(b).foregroundColor(DS.ink) + Text(c).foregroundColor(DS.ink3)).textSelection(.enabled).frame(maxWidth: .infinity, alignment: .leading) }
            else { Text("No such verse").foregroundStyle(DS.warn) }
        }.font(DS.small)
    }
}
/// The part between the words two texts begin and end with alike.
struct WordDifference: Equatable {
    var before: (String, String, String), after: (String, String, String)
    init(_ a: String, _ b: String) {
        let x = a.components(separatedBy: " "), y = b.components(separatedBy: " ")
        var i = 0, j = 0
        while i < min(x.count, y.count), x[i] == y[i] { i += 1 }
        while j < min(x.count, y.count) - i, x[x.count - 1 - j] == y[y.count - 1 - j] { j += 1 }
        func cut(_ w: [String]) -> (String, String, String) {
            let l = w[..<i].joined(separator: " "), m = w[i..<(w.count - j)].joined(separator: " "), r = w[(w.count - j)...].joined(separator: " ")
            return (l.isEmpty || m.isEmpty && r.isEmpty ? l : l + " ", m.isEmpty || r.isEmpty ? m : m + " ", r)
        }
        before = cut(x); after = cut(y)
    }
    static func == (a: Self, b: Self) -> Bool { a.before == b.before && a.after == b.after }
}
