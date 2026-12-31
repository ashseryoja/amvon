import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.Interchange

/// Backups of the workspace, what is different in the chosen one, and a way to put it back.
Item {
    id: root
    readonly property var backups: Pages.backups
    Component.onCompleted: backups.appear()
    Working { page: "backups"; content: page }
    Ask { id: ask }
    Component {
        id: page
        ColumnLayout {
            spacing: 0
            PanelHeader {
                title: "Backups"; detail: root.backups.count > 0 ? String(root.backups.count) : ""
                DSButton { text: "Back up now"; kind: "primary"; onClicked: root.backups.makeNow() }
                MoreMenu {
                    menu: DSMenu {
                        DSMenuItem { text: "Open a backup file…"; onTriggered: root.backups.openFile() }
                        DSMenuItem { text: "Open an Amvon folder from another computer…"; onTriggered: root.backups.openFolder() }
                        DSMenuItem { text: "Show in File Explorer"; onTriggered: root.backups.reveal(root.backups.selected) }
                        DSMenuItem { text: "Backup settings…"; onTriggered: App.ui.openSettings("interchange") }
                    }
                }
            }
            EmptyState { visible: root.backups.count === 0; Layout.fillWidth: true; Layout.fillHeight: true; symbol: "clock.arrow.circlepath"; title: "No backups yet"; hint: Interchange.options.backupSchedule === "off" ? "Automatic backups are off. Turn them on in Settings." : "Amvon makes the first one by itself soon." }
            RowLayout {
                visible: root.backups.count > 0
                spacing: 0
                Layout.fillWidth: true; Layout.fillHeight: true
                ListView {
                    id: rows
                    Layout.preferredWidth: 300; Layout.fillHeight: true
                    leftMargin: DS.space.m; rightMargin: DS.space.m; topMargin: DS.space.m; bottomMargin: DS.space.m; spacing: 2; clip: true; boundsBehavior: Flickable.StopAtBounds
                    model: root.backups.files
                    ScrollBar.vertical: SlimScrollBar {}
                    WheelScroll { flickable: rows }
                    delegate: ListRow {
                        id: row
                        required property string key
                        required property string date
                        required property string kind
                        required property string size
                        required property bool foreign
                        width: rows.width - 2 * DS.space.m; height: 45
                        selected: root.backups.selected === key
                        focusPolicy: Qt.TabFocus
                        Accessible.role: Accessible.RadioButton; Accessible.name: date + ", " + kind + ", " + size; Accessible.checked: selected
                        onClicked: root.backups.selected = key
                        ColumnLayout {
                            Layout.fillWidth: true; spacing: 2
                            Text { Layout.fillWidth: true; text: row.date; font: DS.body; color: row.inkColor; elide: Text.ElideRight }
                            Text { text: row.kind; font: DS.small; color: DS.ink3 }
                        }
                        Text { text: row.size; font: DS.small; color: DS.ink3 }
                        MouseArea { parent: row; anchors.fill: parent; acceptedButtons: Qt.RightButton; onClicked: menu.popup() }
                        DSMenu {
                            id: menu
                            DSMenuItem { text: "Show in File Explorer"; onTriggered: root.backups.reveal(row.key) }
                            DSMenuItem { visible: !row.foreign; height: visible ? implicitHeight : 0; text: "Move to Recycle Bin"; onTriggered: root.backups.remove(row.key) }
                        }
                    }
                }
                Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: DS.line }
                Loader { Layout.fillWidth: true; Layout.fillHeight: true; sourceComponent: root.backups.problem !== "" ? unreadable : !root.backups.compared ? comparing : root.backups.parts.length === 0 ? equal : parts }
            }
        }
    }
    Component { id: unreadable; EmptyState { symbol: "exclamationmark.triangle"; title: "This backup cannot be read"; hint: root.backups.problem } }
    Component { id: equal; EmptyState { symbol: "equal.circle"; title: "Nothing to restore"; hint: "Everything in this backup is the same as now." } }
    Component { id: comparing; Item { Text { anchors.centerIn: parent; text: "Comparing"; font: DS.small; color: DS.ink3 } } }
    Component {
        id: parts
        ColumnLayout {
            spacing: 0
            ScrollColumn {
                Layout.fillWidth: true; Layout.fillHeight: true
                inset: DS.space.l; spacing: DS.space.s
                SectionLabel { text: "What to put back" }
                Repeater {
                    model: root.backups.parts
                    CheckRow { required property var modelData; title: modelData.title; detail: modelData.detail; symbol: modelData.symbol; tip: modelData.names; on: root.backups.chosen.indexOf(modelData.id) >= 0; onPicked: root.backups.toggle(modelData.id) }
                }
                Text { visible: text !== ""; Layout.fillWidth: true; Layout.margins: DS.space.m; text: root.backups.same; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap }
            }
            Footer {
                Text { Layout.fillWidth: true; text: "Newer files stay"; font: DS.small; color: DS.ink3 }
                DSButton { text: "Restore…"; kind: "outline"; enabled: root.backups.chosen.length > 0; onClicked: ask.ask("Put back what you chose?", "The present state is backed up first, so you can return to it.", "Restore", () => root.backups.restore(), false) }
            }
        }
    }
}
