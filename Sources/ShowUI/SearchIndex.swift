import AppKit
import Foundation
import Core
import ProFormat

struct SearchHit: Identifiable, Equatable, Sendable {
    var url: URL, name: String
    /// The slide whose words match and its number in group order; nil when only the name matches.
    var cueID: String?, slide: Int?, snippet: String?
    var score: Int
    var id: URL { url }
}

/// Names and words of every presentation in the libraries. Lives in memory and reads files again only when they changed.
actor SearchIndex {
    private struct Slide { var cue: String; var text: String; var folded: String }
    private struct Entry { var stamp: Date; var size: Int; var name: String; var folded: String; var slides: [Slide] }
    private var entries: [URL: Entry] = [:]
    private var layers: [URL: (stamp: Date, size: Int, announces: Bool)] = [:]
    private(set) var isComplete = false
    var count: Int { entries.count }

    /// Case, accents and punctuation do not matter when searching; neither does ё.
    static func fold(_ s: String) -> String {
        var out = "", gap = false
        for u in s.folding(options: [.caseInsensitive, .diacriticInsensitive, .widthInsensitive], locale: nil).unicodeScalars {
            if CharacterSet.alphanumerics.contains(u) { if gap, !out.isEmpty { out.append(" ") }; gap = false; out.unicodeScalars.append(u) }
            else if u != "'" && u != "’" && u != "ʼ" { gap = true }
        }
        return out
    }
    /// Which of these files belong to the announcements. Quick: it opens a file without reading its slides, and only when it changed.
    func announcements(_ urls: [URL]) -> Set<URL> {
        var out: Set<URL> = []
        for url in urls {
            guard let v = try? url.resourceValues(forKeys: [.contentModificationDateKey, .fileSizeKey]), let stamp = v.contentModificationDate else { continue }
            let size = v.fileSize ?? 0
            if layers[url]?.stamp != stamp || layers[url]?.size != size {
                let on = autoreleasepool { (try? Data(contentsOf: url, options: .mappedIfSafe)).map(ProPresentation.isAnnouncement) ?? false }
                layers[url] = (stamp, size, on)
            }
            if layers[url]?.announces == true { out.insert(url.standardizedFileURL) }
        }
        return out
    }
    func update(_ urls: [URL]) async {
        let wanted = Set(urls)
        entries = entries.filter { wanted.contains($0.key) }
        for (n, url) in urls.enumerated() {
            if Task.isCancelled { return }
            guard let v = try? url.resourceValues(forKeys: [.contentModificationDateKey, .fileSizeKey]), let stamp = v.contentModificationDate else { continue }
            let size = v.fileSize ?? 0
            if let e = entries[url], e.stamp == stamp, e.size == size { continue }
            let name = url.deletingPathExtension().lastPathComponent
            var e = Entry(stamp: stamp, size: size, name: name, folded: Self.fold(name), slides: [])
            if let data = try? Data(contentsOf: url), let p = try? ProPresentation(data: data) {
                e.slides = autoreleasepool {
                    p.sequence(arrangement: "").compactMap { _, cue in
                        // Its own reading of the text, so that indexing does not push open slides out of the shared cache.
                        let t = (cue.slide?.elements ?? []).compactMap { $0.rtf.flatMap { NSAttributedString(rtf: $0, documentAttributes: nil)?.string } }.filter { !$0.isEmpty }.joined(separator: "\n")
                        return t.isEmpty ? nil : Slide(cue: cue.id, text: t, folded: Self.fold(t))
                    }
                }
            }
            entries[url] = e
            if n % 8 == 7 { await Task.yield() } // let a search in between
        }
        isComplete = true
    }
    /// Every word must appear: in the name, or together on one slide, or spread over the song. Names come first.
    func search(_ query: String, limit: Int = 200) -> [SearchHit] {
        let q = Self.fold(query), words = q.split(separator: " ").map(String.init)
        guard !words.isEmpty else { return [] }
        var hits: [SearchHit] = []
        for (url, e) in entries {
            let inName = words.filter { e.folded.contains($0) }.count == words.count
            var hit = SearchHit(url: url, name: e.name, score: 0)
            if inName { hit.score = e.folded == q ? 1000 : e.folded.hasPrefix(q) ? 900 : e.folded.contains(q) ? 800 : 700 }
            let exact = e.slides.firstIndex { $0.folded.contains(q) }
            let best = exact ?? e.slides.firstIndex { s in words.allSatisfy { s.folded.contains($0) } }
            if let i = best {
                hit.cueID = e.slides[i].cue; hit.slide = i + 1; hit.snippet = Self.line(e.slides[i].text, words); hit.score = max(hit.score, exact != nil ? 500 : 400)
            } else if !inName {
                guard words.allSatisfy({ w in e.folded.contains(w) || e.slides.contains { $0.folded.contains(w) } }) else { continue }
                hit.score = 200; hit.snippet = e.slides.lazy.compactMap { Self.line($0.text, words, strict: true) }.first
            }
            hits.append(hit)
        }
        return Array(hits.sorted { ($1.score, $0.name) < ($0.score, $1.name) }.prefix(limit))
    }
    private static func line(_ text: String, _ words: [String], strict: Bool = false) -> String? {
        let lines = text.components(separatedBy: .newlines).map { $0.trimmingCharacters(in: .whitespaces) }.filter { !$0.isEmpty }
        func hits(_ l: String) -> Int { let f = fold(l); return words.filter { f.contains($0) }.count }
        guard let best = lines.max(by: { hits($0) < hits($1) }), !strict || hits(best) > 0 else { return nil }
        return best
    }
}
