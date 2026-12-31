import Foundation

/// Verses found by their words, while the words are being typed.
@MainActor final class WordSearch: ObservableObject {
    @Published private(set) var hits: [BibleSearch.Hit] = []
    /// How many verses have the words, also those that are not listed.
    @Published private(set) var total = 0
    /// The hit Return means.
    @Published private(set) var chosen = 0
    /// What is listed belongs to older words.
    @Published private(set) var isRunning = false
    private var task: Task<Void, Never>?, waiting: [() -> Void] = []

    /// `text`: nil when there is none. `book`: nil for all of them.
    func run(_ words: String, in text: BibleSearch?, book: String?) {
        task?.cancel(); waiting = []; chosen = 0
        let words = words.trimmingCharacters(in: .whitespacesAndNewlines)
        guard words.count > 1, let text else { if isRunning { isRunning = false }; if !hits.isEmpty || total > 0 { hits = []; total = 0 }; return }
        if !isRunning { isRunning = true }
        task = Task { [weak self] in
            try? await Task.sleep(for: .milliseconds(60)); if Task.isCancelled { return }
            let found = await Task.detached(priority: .userInitiated) { text.search(words, in: book) }.value
            if !Task.isCancelled { self?.take(found.hits, found.total) }
        }
    }
    private func take(_ h: [BibleSearch.Hit], _ n: Int) {
        hits = h; total = n; isRunning = false
        let all = waiting; waiting = []; all.forEach { $0() }
    }
    /// Keys pressed faster than the search mean its result, not the one before. Other words make them pointless.
    func whenFound(_ act: @escaping () -> Void) { if isRunning { waiting.append(act) } else { act() } }
    var hit: BibleSearch.Hit? { hits.indices.contains(chosen) ? hits[chosen] : nil }
    func choose(_ h: BibleSearch.Hit) { if let i = hits.firstIndex(of: h), i != chosen { chosen = i } }
    /// False at the end of the list.
    func move(_ d: Int) -> Bool { guard hits.indices.contains(chosen + d) else { return false }; chosen += d; return true }
}
