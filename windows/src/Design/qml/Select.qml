import QtQuick
import QtQuick.Controls.Basic

/// A choice from a list that opens. `items`: [{value, title}] or plain words. `onPicked: v => model.kind = v`
AbstractButton {
    id: root
    property var items: []
    property var value
    property string placeholder: "Choose…"
    signal picked(var value)
    function valueOf(i) { return i !== null && typeof i === "object" ? i.value : i }
    function titleOf(i) { return i !== null && typeof i === "object" ? i.title : String(i) }
    readonly property string shown: { for (const i of items) if (valueOf(i) === value) return titleOf(i); return "" }
    implicitHeight: DS.height.control
    implicitWidth: 150
    opacity: enabled ? 1 : 0.35
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.ComboBox
    Accessible.name: shown
    onClicked: menu.popup(root, 0, root.height + 4)
    Keys.onDownPressed: menu.popup(root, 0, root.height + 4)
    contentItem: Item {
        Text { anchors { left: parent.left; leftMargin: DS.space.m; right: arrow.left; rightMargin: 4; verticalCenter: parent.verticalCenter } text: root.shown || root.placeholder; font: DS.body; color: root.shown ? DS.ink : DS.ink4; elide: Text.ElideRight }
        Symbol { id: arrow; anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter } name: "chevron.up.chevron.down"; size: 13; color: DS.ink3 }
    }
    background: Rectangle { radius: DS.radius.s; color: root.hovered ? DS.hover : DS.well; border.color: root.visualFocus || menu.visible ? DS.line3 : DS.line }
    DSMenu {
        id: menu
        minimumWidth: root.width
        Instantiator {
            model: root.items
            delegate: DSMenuItem { required property var modelData; text: root.titleOf(modelData); checkable: true; checked: root.valueOf(modelData) === root.value; onTriggered: root.picked(root.valueOf(modelData)) }
            onObjectAdded: (i, o) => menu.insertItem(i, o)
            onObjectRemoved: (i, o) => menu.removeItem(o)
        }
    }
}
