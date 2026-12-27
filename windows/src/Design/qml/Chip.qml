import QtQuick
Rectangle {
    id: root
    property string text
    property color dot: "transparent"
    implicitWidth: row.implicitWidth + 16; implicitHeight: DS.height.chip; radius: height / 2; color: DS.raised
    Row {
        id: row
        anchors.centerIn: parent; spacing: 5
        Rectangle { visible: root.dot.a > 0; anchors.verticalCenter: parent.verticalCenter; width: 6; height: 6; radius: 3; color: root.dot }
        Text { anchors.verticalCenter: parent.verticalCenter; text: root.text; font: DS.caption; color: DS.ink2 }
    }
}
