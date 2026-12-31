import SwiftUI
import Core
import Render

struct InterchangeSettingsPage: View {
    @ObservedObject var model: InterchangeModel
    var body: some View {
        let o = model.options
        VStack(alignment: .leading, spacing: DS.Space.xxl) {
            VStack(spacing: DS.Space.m) {
                SectionLabel("Automatic backups")
                Field("How often") { Segments(model.bind(\.backupSchedule), InterchangeSettings.Schedule.allCases.map { .init($0, $0.title) }) }
                if o.backupSchedule != .off { Field("Keep the last") { CountField("Automatic backups to keep", model.bind(\.backupLimit), in: 1...100) } }
                Toggle("Include pictures, videos and sounds", isOn: model.bind(\.backupIncludesMedia)).toggleStyle(.ds)
                Field("Folder") {
                    Choice("Folder for backups", current: o.backupFolder.map { ($0 as NSString).abbreviatingWithTildeInPath } ?? "Inside the workspace", symbol: "folder", look: .pill) {
                        Button("Inside the workspace") { model.options.backupFolder = nil }
                        Button("Choose folder…") { Task { if let u = await model.choose("Choose a folder for backups, best on another disk", folders: true, files: false).first { model.options.backupFolder = u.path } } }
                    }.frame(maxWidth: 320, alignment: .trailing)
                }
                HStack { Text("A backup is made only when something changed, and never while the audience output is on.").font(DS.small).foregroundStyle(DS.ink3); Spacer(minLength: 0) }
                HStack { Button("Show backups") { model.open(.backups) }.buttonStyle(.ds(.outline)); Spacer() }
            }
            VStack(spacing: DS.Space.m) {
                SectionLabel("New presentations")
                Field("Library") { LibraryMenu(model: model).fixedSize() }
                Field("Style of imported text") { ThemeMenu(model: model, choice: model.bind(\.lyricTheme)).fixedSize() }
            }
        }.task { await model.loadThemes() }
    }
}
