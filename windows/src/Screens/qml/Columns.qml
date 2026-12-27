import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// Settings in two columns, as wide as the window allows.
RowLayout {
    property alias first: one.data
    property alias second: two.data
    spacing: DS.space.xxl
    uniformCellSizes: true
    ColumnLayout { id: one; Layout.fillWidth: true; Layout.maximumWidth: 420; Layout.alignment: Qt.AlignTop; spacing: DS.space.s }
    ColumnLayout { id: two; Layout.fillWidth: true; Layout.maximumWidth: 420; Layout.alignment: Qt.AlignTop; spacing: DS.space.s }
}
