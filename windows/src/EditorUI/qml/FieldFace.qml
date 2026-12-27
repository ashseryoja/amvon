import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design

/// A quiet button that shows what is chosen and opens something to choose from.
AbstractButton {
    id: root
    required property string label
    property bool isWarning: false
    property bool isOpen: false
    property string tip: label
    Layout.fillWidth: true
    implicitWidth: 72; implicitHeight: DS.height.control
    opacity: enabled ? 1 : 0.35
    focusPolicy: Qt.TabFocus
    Accessible.name: label
    Accessible.description: text
    contentItem: Item {
        Text { anchors { left: parent.left; leftMargin: DS.space.m; right: arrow.left; rightMargin: DS.space.xs; verticalCenter: parent.verticalCenter } text: root.text; font: DS.body; color: root.isWarning ? DS.warn : DS.ink; elide: Text.ElideRight }
        Symbol { id: arrow; anchors { right: parent.right; rightMargin: DS.space.s; verticalCenter: parent.verticalCenter } name: "chevron.up.chevron.down"; size: 13; color: DS.ink3 }
    }
    background: Rectangle { radius: DS.radius.s; color: root.hovered ? DS.hover : DS.well; border.color: root.visualFocus || root.isOpen ? DS.line3 : DS.line }
    Tip { text: root.tip; shown: root.hovered && !root.isOpen && !root.down }
}
