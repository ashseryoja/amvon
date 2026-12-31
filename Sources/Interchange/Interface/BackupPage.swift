import SwiftUI
import Core
import ProFormat
import Render

/// Backups that were made, what is different in them, and what to put back.
struct BackupPage: View {
    @ObservedObject var model: InterchangeModel
    @ObservedObject var keeper: BackupKeeper
    @State private var selected: URL?
    @State private var parts: [Backups.Part]?
    @State private var chosen: Set<String> = []
    @State private var problem: String?
    @State private var asks = false
    @State private var other: BackupFile?
    private var files: [BackupFile] { (other.map { o in keeper.files.contains(o) ? [] : [o] } ?? []) + keeper.files }
    var body: some View {
        Working(job: model.job(.backups), model: model) {
            VStack(spacing: 0) {
                PanelHeader("Backups", detail: keeper.files.isEmpty ? nil : keeper.files.count.formatted()) {
                    Button("Back up now") { model.backUpNow() }.buttonStyle(.ds(.primary))
                    IconMenu("ellipsis", "More") { Button("Open a backup file…") { Task { await openFile() } }; Button("Show in Finder") { NSWorkspace.shared.activateFileViewerSelecting([selected ?? keeper.folder]) }; Button("Backup settings…") { settings() } }
                }
                if files.isEmpty {
                    EmptyState("clock.arrow.circlepath", "No backups yet", hint: model.options.backupSchedule == .off ? "Automatic backups are off." : "Amvon makes the first one by itself soon.") { if model.options.backupSchedule == .off { Button("Backup settings…") { settings() }.buttonStyle(.ds(.outline)) } }
                } else {
                    HStack(spacing: 0) {
                        ScrollView { LazyVStack(spacing: 2) { ForEach(files) { row($0) } }.padding(DS.Space.m) }.frame(width: 300)
                        Hairline(vertical: true)
                        preview.frame(maxWidth: .infinity, maxHeight: .infinity)
                    }
                }
            }
        }.task { await keeper.refresh(); if selected == nil { selected = files.first?.url } }
            .task(id: selected) { await compare() }
    }
    private func settings() { model.context.ui.openSettings("interchange") }
    private func row(_ b: BackupFile) -> some View {
        Button { selected = b.url } label: {
            HStack { VStack(alignment: .leading, spacing: 2) { Text(b.created.formatted(date: .abbreviated, time: .shortened)); Text(b == other ? "From a file" : b.manifest.kind.title).font(DS.small).foregroundStyle(DS.ink3) }; Spacer(); Text(b.size).font(DS.small).foregroundStyle(DS.ink3).monospacedDigit() }.padding(.vertical, DS.Space.s).dsRow(selected: selected == b.url)
        }.buttonStyle(.plain).contextMenu { Button("Show in Finder") { NSWorkspace.shared.activateFileViewerSelecting([b.url]) }; if b != other { Button("Move to Trash") { keeper.delete(b); if selected == b.url { selected = files.first?.url } } } }.accessibilityAddTraits(selected == b.url ? .isSelected : [])
    }
    private func compare() async {
        parts = nil; chosen = []; problem = nil
        guard let u = selected, let b = files.first(where: { $0.url == u }) else { return }
        let root = model.ws.root
        do { let p = try await offMain { try Backups.compare(b, with: root) }; if Task.isCancelled { return }; parts = p; chosen = Set(p.filter(\.differs).map(\.id)) } catch { problem = error.localizedDescription }
    }
    private func openFile() async {
        guard let u = await model.choose("Choose an Amvon backup", extensions: [Backups.fileExtension]).first else { return }
        do { other = try await offMain { try Backups.open(u) }; selected = u } catch { var r = Report("Backup"); r.add(.failed, u.lastPathComponent, error.localizedDescription); model.job(.backups).report = r }
    }
    @ViewBuilder private var preview: some View {
        if let problem { EmptyState("exclamationmark.triangle", "This backup cannot be read", hint: problem) }
        else if let parts {
            if !parts.contains(where: \.differs) { EmptyState("equal.circle", "Nothing to restore", hint: "Everything in this backup is the same as now.") } else {
                VStack(spacing: 0) {
                    ScrollView {
                        VStack(spacing: DS.Space.s) {
                            SectionLabel("What to put back")
                            ForEach(parts.filter(\.differs)) { p in
                                CheckRow(p.title, detail: words(p), symbol: p.symbol, isOn: Binding { chosen.contains(p.id) } set: { if $0 { chosen.insert(p.id) } else { chosen.remove(p.id) } }).help((p.missing.prefix(15) + p.changed.prefix(15)).joined(separator: "\n"))
                            }
                            let same = parts.filter { !$0.differs }.map { $0.title.lowercased(with: nil) }
                            if !same.isEmpty { Text("The same as now: \(same.joined(separator: ", "))").font(DS.small).foregroundStyle(DS.ink3).frame(maxWidth: .infinity, alignment: .leading).padding(DS.Space.m) }
                        }.padding(DS.Space.l)
                    }
                    Footer { Text("Newer files stay").font(DS.small).foregroundStyle(DS.ink3); Spacer(); Button("Restore…") { asks = true }.buttonStyle(.ds(.outline)).disabled(chosen.isEmpty) }
                }.confirmationDialog("Put back what you chose?", isPresented: $asks) { Button("Restore") { restore() }; Button("Cancel", role: .cancel) {} } message: { Text("The present state is backed up first, so you can return to it.") }
            }
        } else if selected != nil { Text("Comparing").font(DS.small).foregroundStyle(DS.ink3) }
    }
    private func words(_ p: Backups.Part) -> String { p.id.hasPrefix("Settings/") ? (p.missing.isEmpty ? "differs" : "missing now") : [p.missing.isEmpty ? nil : "\(p.missing.count) missing now", p.changed.isEmpty ? nil : "\(p.changed.count) changed"].compactMap { $0 }.joined(separator: ", ") }
    private func restore() {
        guard let u = selected, let b = files.first(where: { $0.url == u }) else { return }
        let p = chosen
        model.job(.backups).run("Restoring") { j in let r = await keeper.restore(b, parts: p) { j.show($0) }; await compare(); return r }
    }
}
