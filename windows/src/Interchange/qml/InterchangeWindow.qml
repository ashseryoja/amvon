import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Interchange

/// The one window of this module besides the Bible: pages on the left, the current one on the right.
RowLayout {
    id: root
    spacing: 0
    Component.onCompleted: Interchange.loadThemes()
    ColumnLayout {
        Layout.preferredWidth: 216 - 2 * DS.space.l; Layout.maximumWidth: 216 - 2 * DS.space.l; Layout.fillHeight: true; Layout.margins: DS.space.l
        spacing: 2
        Repeater {
            model: Pages.pages
            ColumnLayout {
                id: entry
                required property var modelData
                Layout.fillWidth: true; spacing: 2
                SectionLabel { visible: text !== ""; text: ({ propresenter: "Bring in", export: "Workspace" })[entry.modelData.id] || ""; Layout.leftMargin: DS.space.m; Layout.topMargin: entry.modelData.id === "export" ? DS.space.xl : DS.space.xs; Layout.bottomMargin: DS.space.xs }
                ListRow {
                    id: row
                    selected: Pages.page === entry.modelData.id
                    focusPolicy: Qt.TabFocus
                    Accessible.role: Accessible.PageTab; Accessible.name: entry.modelData.title; Accessible.selected: selected
                    onClicked: Pages.page = entry.modelData.id
                    Symbol { Layout.preferredWidth: 20; name: entry.modelData.symbol; size: 16; color: row.inkColor }
                    Text { Layout.fillWidth: true; text: entry.modelData.title; font: DS.body; color: row.inkColor; elide: Text.ElideRight }
                }
            }
        }
        Item { Layout.fillHeight: true }
    }
    Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: DS.line }
    Loader {
        Layout.fillWidth: true; Layout.fillHeight: true
        sourceComponent: ({ propresenter: source, text: draft, files: files, export: exports, media: media, backups: backups })[Pages.page]
    }
    Component { id: source; SourcePage {} }
    Component { id: draft; TextPage {} }
    Component { id: files; FilesPage {} }
    Component { id: exports; ExportPage {} }
    Component { id: media; MediaPage {} }
    Component { id: backups; BackupPage {} }
}
