import QtQuick
import QtQuick.Controls.Basic
/// `ScrollBar.vertical: SlimScrollBar {}` on any ListView, GridView or Flickable.
ScrollBar {
    id: root
    padding: 2
    minimumSize: 0.06
    contentItem: Rectangle { implicitWidth: root.hovered || root.pressed ? 7 : 5; implicitHeight: root.hovered || root.pressed ? 7 : 5; radius: width / 2; color: root.pressed ? DS.line3 : DS.white(0.22); opacity: root.size < 1 && (root.active || root.hovered) ? 1 : 0; Behavior on opacity { NumberAnimation { duration: DS.base } } Behavior on implicitWidth { NumberAnimation { duration: DS.quick } } }
    background: null
}
