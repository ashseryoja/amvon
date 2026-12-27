import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// Settings that belong together: a caption and space, no box.
ColumnLayout {
    id: root
    property string title
    default property alias parts: body.data
    Layout.fillWidth: true; Layout.bottomMargin: DS.space.m
    spacing: DS.space.s
    SectionLabel { text: root.title }
    ColumnLayout { id: body; Layout.fillWidth: true; spacing: DS.space.s }
}
