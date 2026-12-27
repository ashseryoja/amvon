import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.ShowUI

/// Something is wrong with the file of the open presentation.
Rectangle {
    visible: Show.problem !== ""
    implicitHeight: line.implicitHeight + 2 * DS.space.m
    color: Qt.rgba(DS.warn.r, DS.warn.g, DS.warn.b, 0.10)
    RowLayout {
        id: line
        anchors { fill: parent; leftMargin: DS.space.xl; rightMargin: DS.space.l; topMargin: DS.space.m; bottomMargin: DS.space.m }
        spacing: DS.space.m
        Symbol { name: "exclamationmark.triangle"; size: 16; color: DS.warn }
        Text { Layout.fillWidth: true; text: Show.problem; font: DS.small; color: DS.ink; wrapMode: Text.Wrap; Accessible.role: Accessible.AlertMessage }
        DSButton { text: "Reload"; tip: "Open the version on disk and drop the changes made here"; onClicked: Show.reloadFromDisk() }
        DSButton { text: "Save a copy"; kind: "outline"; tip: "Keep the changes made here in a new presentation"; onClicked: Show.saveCopy() }
    }
}
