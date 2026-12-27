import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Interchange

/// What an import, export or restore did.
ColumnLayout {
    id: root
    required property var job
    readonly property var looks: [{ symbol: "checkmark", color: DS.good }, { symbol: "info", color: DS.ink3 }, { symbol: "arrow.turn.down.right", color: DS.warn }, { symbol: "xmark", color: DS.bad }]
    spacing: 0
    DefaultKey { onActivated: root.job.close() }
    PanelHeader { title: root.job.title; detail: root.job.cancelled ? "Stopped" : "" }
    ListView {
        id: list
        Layout.fillWidth: true; Layout.fillHeight: true
        leftMargin: DS.space.xl; rightMargin: DS.space.xl; topMargin: DS.space.xl; bottomMargin: DS.space.xl
        spacing: DS.space.l; clip: true; boundsBehavior: Flickable.StopAtBounds
        model: root.job.lines
        ScrollBar.vertical: SlimScrollBar {}
        WheelScroll { flickable: list }
        delegate: RowLayout {
            id: line
            required property var modelData
            width: Math.min(640, list.width - 2 * DS.space.xl); spacing: DS.space.l
            Accessible.role: Accessible.StaticText; Accessible.name: modelData.detail ? modelData.text + ". " + modelData.detail : modelData.text
            Symbol { Layout.alignment: Qt.AlignTop; Layout.topMargin: 2; Layout.preferredWidth: 16; name: root.looks[line.modelData.level].symbol; size: 14; color: root.looks[line.modelData.level].color }
            component Words: TextEdit { Layout.fillWidth: true; readOnly: true; selectByMouse: true; wrapMode: Text.Wrap; textFormat: TextEdit.PlainText; selectionColor: "#ffffff"; selectedTextColor: "#000000" }
            ColumnLayout {
                spacing: 3
                Words { text: line.modelData.text; font: DS.body; color: DS.ink }
                Words { visible: line.modelData.detail !== ""; text: line.modelData.detail; font: DS.small; color: DS.ink3 }
            }
        }
        Text { visible: list.count === 0; x: 0; y: 0; text: root.job.cancelled ? "Stopped before anything was changed" : "Nothing to do"; font: DS.body; color: DS.ink3 }
    }
    Footer {
        IconButton { symbol: "doc.on.doc"; label: "Copy report"; onClicked: root.job.copyReport() }
        IconButton { visible: root.job.location !== ""; symbol: "magnifyingglass"; label: "Show in File Explorer"; onClicked: root.job.reveal() }
        Item { Layout.fillWidth: true }
        DSButton { visible: root.job.opens !== ""; text: "Open"; kind: "outline"; onClicked: Interchange.openInShow(root.job.opens) }
        DSButton { text: "Done"; kind: "primary"; onClicked: root.job.close() }
    }
}
