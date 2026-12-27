import QtQuick
import QtQuick.Layouts
Rectangle {
    property bool vertical: false
    implicitWidth: 1; implicitHeight: 1
    Layout.fillWidth: !vertical; Layout.fillHeight: vertical
    color: DS.line
}
