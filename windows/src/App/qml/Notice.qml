import QtQuick
import Amvon.Design

/// One line for the user at the foot of the window. Errors stay until they are closed.
Rectangle {
    id: root
    property bool isError: false
    function show(t, e) { words.text = t; isError = e; opacity = 1; hide.restart() }
    opacity: 0; visible: opacity > 0
    width: Math.min(row.implicitWidth + 32, parent.width - 80); height: Math.max(40, words.implicitHeight + 20); radius: 20
    color: DS.popup; border.color: DS.line2; z: 100
    Behavior on opacity { NumberAnimation { duration: DS.base } }
    Timer { id: hide; interval: 4000; onTriggered: if (!root.isError) root.opacity = 0 }
    Row {
        id: row
        anchors { left: parent.left; leftMargin: 16; verticalCenter: parent.verticalCenter }
        spacing: DS.space.m
        Symbol { visible: root.isError; anchors.verticalCenter: parent.verticalCenter; name: "exclamationmark.triangle"; color: DS.warn; size: 16 }
        Text { id: words; font: DS.body; color: DS.ink; wrapMode: Text.Wrap; width: Math.min(implicitWidth, 560) }
        IconButton { visible: root.isError; anchors.verticalCenter: parent.verticalCenter; size: 22; symbol: "xmark"; label: "Close"; onClicked: root.opacity = 0 }
    }
}
