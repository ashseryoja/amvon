import QtQuick
import QtQuick.Controls.Basic

/// A segmented choice: the current one is a white pill. `items`: [{value, title, symbol}]. Listen to `picked(value)` and keep `value` bound to your own.
Item {
    id: root
    property var items: []
    property var value
    property bool iconsOnly: false
    /// The room on both sides of a name or icon; less of it where two of these share a narrow row.
    property real inset: 10
    signal picked(var value)
    implicitWidth: row.implicitWidth + 6
    implicitHeight: DS.height.control
    Rectangle { anchors.fill: parent; radius: height / 2; color: DS.raised }
    readonly property Item currentItem: { for (let i = 0; i < repeater.count; ++i) { const it = repeater.itemAt(i); if (it && it.on) return it } return null }
    Rectangle {
        visible: root.currentItem !== null
        x: root.currentItem ? row.x + root.currentItem.x : 0; y: 3
        width: root.currentItem ? root.currentItem.width : 0; height: 24; radius: 12; color: "#ffffff"
        Behavior on x { NumberAnimation { duration: DS.base; easing.type: Easing.OutCubic } }
        Behavior on width { NumberAnimation { duration: DS.base; easing.type: Easing.OutCubic } }
    }
    Row {
        id: row
        x: 3; y: 3; spacing: 2
        Repeater {
            id: repeater
            model: root.items
            AbstractButton {
                id: b
                required property var modelData
                readonly property bool on: modelData.value === root.value
                readonly property bool words: !root.iconsOnly || !modelData.symbol
                height: 24; implicitWidth: line.implicitWidth + 2 * root.inset
                focusPolicy: Qt.TabFocus
                Accessible.name: modelData.title
                Accessible.role: Accessible.RadioButton
                Accessible.checked: on
                onClicked: root.picked(modelData.value)
                contentItem: Item {
                    Row {
                        id: line
                        anchors.centerIn: parent; spacing: 5
                        Symbol { visible: !!b.modelData.symbol; anchors.verticalCenter: parent.verticalCenter; name: b.modelData.symbol || ""; size: 14; color: b.on ? "#000000" : DS.ink2 }
                        Text { visible: b.words; anchors.verticalCenter: parent.verticalCenter; text: b.modelData.title; font: DS.text(12, Font.Medium); color: b.on ? "#000000" : b.hovered ? DS.ink : DS.ink2 }
                    }
                }
                background: Rectangle { radius: 12; color: "transparent"; border.color: DS.line3; border.width: b.visualFocus ? 1 : 0 }
                Tip { text: b.words ? "" : b.modelData.title; shown: b.hovered }
            }
        }
    }
}
