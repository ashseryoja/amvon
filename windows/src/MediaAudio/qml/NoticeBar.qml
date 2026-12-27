import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

/// Messages for the operator, with the next step when there is one.
Item {
    id: root
    readonly property var now: Media.notice
    visible: now.text !== undefined
    implicitHeight: visible ? line.implicitHeight + 2 * DS.space.m : 0
    Layout.fillWidth: true
    RowLayout {
        id: line
        anchors { left: parent.left; right: parent.right; leftMargin: DS.space.l; rightMargin: DS.space.l; verticalCenter: parent.verticalCenter }
        spacing: DS.space.m
        Symbol { Layout.alignment: Qt.AlignTop; Layout.topMargin: 2; name: root.now.isError ? "exclamationmark.triangle" : "checkmark.circle"; size: 15; color: root.now.isError ? DS.bad : DS.good }
        Text { Layout.fillWidth: true; Layout.minimumHeight: 18; verticalAlignment: Text.AlignVCenter; text: root.now.text || ""; font: DS.small; color: DS.ink2; wrapMode: Text.Wrap; Accessible.role: Accessible.AlertMessage; Accessible.name: text }
        LinkButton { visible: text !== ""; text: root.now.button || ""; onClicked: Media.useNotice() }
        IconButton { symbol: "xmark"; label: "Dismiss"; size: 24; onClicked: Media.dismiss() }
    }
}
