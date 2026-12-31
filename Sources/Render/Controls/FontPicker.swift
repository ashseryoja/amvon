import AppKit
import SwiftUI

/// The fonts of this Mac.
@MainActor public enum FontList {
    public static let families: [String] = NSFontManager.shared.availableFontFamilies.filter { !$0.hasPrefix(".") }.sorted { $0.localizedStandardCompare($1) == .orderedAscending }
    /// The styles of a family with the exact name of each.
    public static func faces(_ family: String) -> [(name: String, title: String)] { (NSFontManager.shared.availableMembers(ofFontFamily: family) ?? []).compactMap { m in (m.first as? String).map { ($0, m.count > 1 ? m[1] as? String ?? $0 : $0) } } }
    static var recent: [String] { get { (UserDefaults.standard.stringArray(forKey: "editor.recentFonts") ?? []).filter(families.contains) } set { UserDefaults.standard.set(Array(newValue.prefix(5)), forKey: "editor.recentFonts") } }
    /// The families that have every letter of `text`; nil when it has no letters.
    static func able(toWrite text: String) async -> Set<String>? {
        let all = families, letters = text.unicodeScalars.filter(\.properties.isAlphabetic); guard !letters.isEmpty else { return nil }
        return await Task.detached(priority: .userInitiated) {
            Set(all.filter { f in guard let set = NSFont(descriptor: NSFontDescriptor(fontAttributes: [.family: f]), size: 12)?.coveredCharacterSet else { return false }; return letters.allSatisfy(set.contains) })
        }.value
    }
}

/// A font family, chosen from a list that can be searched.
public struct FontPicker: View {
    let family: String?, isMissing: Bool, sample: String, set: (String) -> Void
    @State private var open = false
    /// `family` nil: several fonts are in use. `sample`: words the font is for; fonts with these letters come first.
    public init(_ family: String?, isMissing: Bool = false, sample: String = "", set: @escaping (String) -> Void) { self.family = family; self.isMissing = isMissing; self.sample = sample; self.set = set }
    public var body: some View {
        Button { open = true } label: { ChoiceFace(family ?? "Several fonts", isWarning: isMissing) }.buttonStyle(.plain)
            .help(isMissing ? "“\(family ?? "")” is not installed on this Mac. The slide shows a similar font and keeps the name." : "Font").accessibilityLabel("Font").accessibilityValue(family ?? "Several fonts")
            .popover(isPresented: $open, arrowEdge: .leading) { FontMenu(current: family, sample: sample) { f in FontList.recent = [f] + FontList.recent.filter { $0 != f }; set(f) } }
    }
}
struct FontMenu: View {
    let current: String?; var sample = ""; let set: (String) -> Void
    @State private var query = ""
    @State private var able: Set<String>?
    @FocusState private var searching: Bool
    var body: some View {
        let found = query.isEmpty ? FontList.families : FontList.families.filter { $0.localizedCaseInsensitiveContains(query) }, first = able.map { a in found.filter(a.contains) } ?? found, rest = able.map { a in found.filter { !a.contains($0) } } ?? []
        VStack(spacing: 0) {
            TextField("Search fonts", text: $query).dsField().focused($searching).padding(DS.Space.m).onSubmit { if let f = first.first ?? rest.first { set(f) } }
            ScrollViewReader { r in
                ScrollView {
                    LazyVStack(alignment: .leading, spacing: 0) {
                        if query.isEmpty, !FontList.recent.isEmpty { heading("Recent"); ForEach(FontList.recent, id: \.self) { row($0) }; heading(rest.isEmpty ? "All" : "With these letters") }
                        ForEach(first, id: \.self) { row($0).id("all." + $0) }
                        if !rest.isEmpty { heading("Without these letters"); ForEach(rest, id: \.self) { row($0).id("all." + $0) } }
                        if found.isEmpty { Text("No font has this name").font(DS.small).foregroundStyle(DS.ink3).padding(DS.Space.m) }
                    }.padding(.horizontal, DS.Space.s).padding(.bottom, DS.Space.s)
                }.onAppear { searching = true; if let current { r.scrollTo("all." + current, anchor: .center) } }
            }
        }.frame(width: 270, height: 380).preferredColorScheme(.dark).task { if !sample.isEmpty { able = await FontList.able(toWrite: sample) } }
    }
    private func heading(_ t: String) -> some View { SectionLabel(t).padding(.horizontal, DS.Space.m).padding(.vertical, DS.Space.xs) }
    private func row(_ f: String) -> some View { Button { set(f) } label: { Text(f).font(.custom(f, fixedSize: 14)).lineLimit(1).dsRow(selected: f == current) }.buttonStyle(.plain) }
}
