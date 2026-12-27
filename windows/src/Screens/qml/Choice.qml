import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design

/// A menu that looks like a field and shows the current choice.
AbstractButton {
    id: root
    property string label
    property alias name: menu.name
    property alias argument: menu.argument
    property string current
    implicitHeight: DS.height.control
    implicitWidth: 150
    opacity: enabled ? 1 : 0.35
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.ComboBox
    Accessible.name: label + ": " + current
    onClicked: menu.show(root)
    Keys.onDownPressed: menu.show(root)
    contentItem: Item {
        Text { anchors { left: parent.left; leftMargin: DS.space.m; right: arrow.left; rightMargin: DS.space.s; verticalCenter: parent.verticalCenter } text: root.current || "Choose…"; font: DS.body; color: root.current ? DS.ink : DS.ink3; elide: Text.ElideMiddle }
        Symbol { id: arrow; anchors { right: parent.right; rightMargin: DS.space.s; verticalCenter: parent.verticalCenter } name: "chevron.up.chevron.down"; size: 13; color: DS.ink3 }
    }
    background: Rectangle { radius: DS.radius.s; color: root.hovered ? DS.hover : DS.well; border.color: root.visualFocus || menu.visible ? DS.line3 : DS.line }
    Tip { text: root.label; shown: root.hovered && !menu.visible }
    ChoiceMenu { id: menu; name: "" }
}
