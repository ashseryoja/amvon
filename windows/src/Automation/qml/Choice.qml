import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design

/// A choice from a menu, as wide as its words. `items`: [{value, title}].
AbstractButton {
    id: root
    required property string label
    property var items: []
    property var value
    /// Shown instead of the chosen item's name.
    property string shown: { for (const i of items) if (i.value === value) return i.title; return "" }
    property string symbol
    property string placeholder: "Choose…"
    /// Another menu than that of the items, or null when the owner opens something else on a click.
    property DSMenu menu: choices
    function openMenu() { if (menu) menu.popup(root, 0, root.height + 4) }
    signal picked(var value)
    implicitHeight: DS.height.control
    implicitWidth: Math.min(row.implicitWidth + 2 * DS.space.l, 340)
    opacity: enabled ? 1 : 0.35
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.ComboBox
    Accessible.name: label; Accessible.description: shown
    onClicked: openMenu()
    Keys.onDownPressed: if (menu) openMenu(); else clicked()
    contentItem: Item {
        Row {
            id: row
            x: DS.space.l; anchors.verticalCenter: parent.verticalCenter; spacing: DS.space.s
            Symbol { visible: root.symbol !== ""; anchors.verticalCenter: parent.verticalCenter; name: root.symbol; size: 13; color: DS.ink3 }
            Text { id: words; anchors.verticalCenter: parent.verticalCenter; width: Math.min(implicitWidth, 340 - 2 * DS.space.l - 20 - (root.symbol ? 19 : 0)); text: root.shown || root.placeholder; font: DS.small; color: root.shown ? DS.ink : DS.ink3; elide: Text.ElideMiddle }
            Symbol { anchors.verticalCenter: parent.verticalCenter; name: "chevron.down"; size: 11; color: DS.ink3 }
        }
    }
    background: Rectangle { radius: height / 2; color: root.hovered || root.down ? DS.pressed : DS.raised; border.color: DS.line3; border.width: root.visualFocus ? 1 : 0 }
    Tip { text: root.label; shown: root.hovered && !root.down }
    DSMenu {
        id: choices
        Instantiator {
            model: root.menu === choices ? root.items : []
            delegate: DSMenuItem { required property var modelData; text: modelData.title; checkable: true; checked: modelData.value === root.value; onTriggered: root.picked(modelData.value) }
            onObjectAdded: (i, o) => choices.insertItem(i, o)
            onObjectRemoved: (i, o) => choices.removeItem(o)
        }
    }
}
