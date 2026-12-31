import SwiftUI
import Core
import Render

/// The one window of this module besides the Bible: pages on the left, the current one on the right.
struct InterchangeWindow: View {
    @ObservedObject var model: InterchangeModel
    var body: some View {
        HStack(spacing: 0) {
            VStack(alignment: .leading, spacing: 2) {
                ForEach(InterchangeModel.Page.allCases) { p in
                    if p == .export { SectionLabel("Workspace").padding(.horizontal, DS.Space.m).padding(.top, DS.Space.xl).padding(.bottom, DS.Space.xs) }
                    if p == .proPresenter { SectionLabel("Bring in").padding(.horizontal, DS.Space.m).padding(.top, DS.Space.xs).padding(.bottom, DS.Space.xs) }
                    Button { model.page = p } label: { HStack(spacing: DS.Space.m) { Image(systemName: p.symbol).frame(width: 20); Text(p.title) }.dsRow(selected: model.page == p) }.buttonStyle(.plain).accessibilityAddTraits(model.page == p ? .isSelected : [])
                }
                Spacer()
            }.padding(DS.Space.l).frame(width: 216)
            Hairline(vertical: true)
            Group {
                switch model.page {
                case .proPresenter: SourcePage(model: model, source: model.source)
                case .text: TextPage(model: model)
                case .files: FilesPage(model: model)
                case .export: ExportPage(model: model)
                case .media: MediaPage(model: model, media: model.media)
                case .backups: BackupPage(model: model, keeper: model.backups)
                }
            }.id(model.page).frame(maxWidth: .infinity, maxHeight: .infinity)
        }.task { await model.loadThemes() }
    }
}
