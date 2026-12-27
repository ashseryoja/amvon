import QtQuick
import QtQuick.Controls.Basic

/// A small switch with its name on the left: white when on.
/// `Toggle { text: "Loop"; checked: model.loops; onToggled: model.loops = checked }`
AbstractButton {
    id: root
    checkable: true
    focusPolicy: Qt.TabFocus
    font: DS.body
    opacity: enabled ? 1 : 0.35
    implicitHeight: DS.height.control
    implicitWidth: (text ? words.implicitWidth + DS.space.m : 0) + 30
    Accessible.role: Accessible.CheckBox
    contentItem: Item {
        Text { id: words; anchors { left: parent.left; right: knob.left; rightMargin: DS.space.m; verticalCenter: parent.verticalCenter } text: root.text; font: root.font; color: DS.ink; elide: Text.ElideRight }
        Rectangle {
            id: knob
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            width: 30; height: 18; radius: 9
            color: root.checked ? "#ffffff" : DS.raised
            border.width: root.checked && !root.visualFocus ? 0 : 1; border.color: root.visualFocus ? DS.line3 : DS.line2
            Rectangle { width: 12; height: 12; radius: 6; y: 3; x: root.checked ? 15 : 3; color: root.checked ? "#000000" : DS.ink3; Behavior on x { NumberAnimation { duration: DS.base; easing.type: Easing.OutCubic } } }
        }
    }
}
