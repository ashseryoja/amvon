import QtQuick
import QtQuick.Layouts

/// A setting or property: name on the left, control on the right.
RowLayout {
    id: root
    property string title
    default property alias control: right.data
    Layout.fillWidth: true
    Layout.minimumHeight: DS.height.control
    spacing: DS.space.l
    Text { text: root.title; font: DS.body; color: DS.ink2; elide: Text.ElideRight; Layout.fillWidth: true }
    RowLayout { id: right; spacing: DS.space.s; Layout.alignment: Qt.AlignRight | Qt.AlignVCenter }
}
