import QtQuick
import QtQuick.Layouts

/// Heading of a panel: title, optional count, actions on the right.
Item {
    id: root
    property string title
    property string detail
    default property alias actions: row.data
    implicitHeight: 44
    Layout.fillWidth: true
    RowLayout {
        anchors { fill: parent; leftMargin: DS.space.xl; rightMargin: DS.space.l }
        spacing: DS.space.s
        Text { text: root.title; font: DS.display(13); color: DS.ink; elide: Text.ElideRight; Layout.fillWidth: true; Layout.maximumWidth: Math.ceil(implicitWidth); Accessible.role: Accessible.Heading }
        Text { visible: root.detail !== ""; text: root.detail; font: DS.small; color: DS.ink3 }
        Item { Layout.fillWidth: true; Layout.minimumWidth: DS.space.m }
        RowLayout { id: row; spacing: 2 }
    }
}
