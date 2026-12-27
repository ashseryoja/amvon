import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// Properties under a quiet caption. `extra`: buttons beside it.
ColumnLayout {
    id: root
    property string title
    property alias extra: extras.data
    Layout.fillWidth: true
    spacing: DS.space.m
    RowLayout {
        Layout.minimumHeight: 20; spacing: 0
        SectionLabel { text: root.title }
        RowLayout { id: extras; spacing: 0 }
    }
}
