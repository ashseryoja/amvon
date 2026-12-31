import QtQuick
import QtQuick.Templates as T
import Amvon.Design

/// A small round button on a picture. It takes clicks around it too, so that a near miss does not play what lies under it.
T.AbstractButton {
    id: root
    required property string symbol
    required property string label
    implicitWidth: 30; implicitHeight: 30
    focusPolicy: Qt.NoFocus
    hoverEnabled: true
    Accessible.role: Accessible.Button
    Accessible.name: label
    contentItem: Item {
        Rectangle {
            anchors.centerIn: parent; width: 22; height: 22; radius: 11
            color: root.hovered ? "#ffffff" : Qt.rgba(0, 0, 0, 0.6)
            Symbol { anchors.centerIn: parent; name: root.symbol; size: 13; color: root.hovered ? "#000000" : DS.ink }
        }
    }
    Tip { text: root.label; shown: root.hovered && !root.down }
}
