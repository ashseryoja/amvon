import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design
import Amvon.Automation

/// Shows a command in plain words and opens the list to pick another.
AbstractButton {
    id: root
    property var command
    /// False inside a list row, which already has its own background.
    property bool framed: true
    readonly property string words: Automation.title(command)
    signal picked(var command)
    implicitHeight: DS.height.control
    implicitWidth: 240
    focusPolicy: Qt.TabFocus
    Accessible.name: "Action"; Accessible.description: words || "Not chosen"
    onClicked: { list.active = true; list.item.open() }
    contentItem: Item {
        Symbol { id: icon; x: DS.space.m; anchors.verticalCenter: parent.verticalCenter; width: 18; name: Automation.symbol(root.command); size: 16; color: DS.ink3 }
        Text { anchors { left: icon.right; leftMargin: DS.space.m; right: arrow.left; rightMargin: DS.space.m; verticalCenter: parent.verticalCenter } text: root.words || "Choose an action…"; font: DS.body; color: root.words ? DS.ink : DS.ink3; elide: Text.ElideMiddle }
        Symbol { id: arrow; anchors { right: parent.right; rightMargin: DS.space.m; verticalCenter: parent.verticalCenter } name: "chevron.down"; size: 11; color: DS.ink4 }
    }
    background: Rectangle { radius: DS.radius.s; color: root.framed ? (root.hovered ? DS.pressed : DS.raised) : "transparent"; border.color: DS.line3; border.width: root.visualFocus ? 1 : 0 }
    Tip { text: root.words || "Choose what happens"; shown: root.hovered && !root.down }
    Loader { id: list; active: false; sourceComponent: ActionPicker { anchor: root; onPicked: c => { close(); root.picked(c) } onClosed: list.active = false } }
}
