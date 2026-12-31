import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

/// A list row: hover and selection, nothing else. Put its parts inside; they are laid out in a line.
AbstractButton {
    id: root
    property bool selected: false
    property real inset: DS.space.m
    default property alias parts: line.data
    implicitHeight: DS.height.row
    Layout.fillWidth: true
    font: DS.body
    focusPolicy: Qt.NoFocus
    readonly property color inkColor: selected ? DS.ink : DS.ink2
    contentItem: RowLayout {
        id: line
        anchors { fill: parent; leftMargin: root.inset; rightMargin: root.inset }
        spacing: DS.space.m
        Text { id: words; visible: root.text !== ""; text: root.text; font: root.font; color: root.inkColor; elide: Text.ElideRight; Layout.fillWidth: true }
    }
    /// The whole name where the row has no room for it.
    Tip { text: words.text; shown: root.hovered && words.truncated }
    background: Rectangle { radius: DS.radius.s; color: root.selected ? DS.selected : root.hovered ? DS.hover : "transparent"; Behavior on color { ColorAnimation { duration: DS.quick } } }
}
