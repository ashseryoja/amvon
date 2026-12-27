import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// What is being done, how far it is, and a way to stop it. `part` below 0: nobody knows how long it takes.
Item {
    id: root
    property string text
    property real part: -1
    property string count
    signal stopped()
    Accessible.role: Accessible.ProgressBar; Accessible.name: text
    Keys.onEscapePressed: stopped()
    Component.onCompleted: forceActiveFocus()
    ColumnLayout {
        anchors.centerIn: parent
        spacing: DS.space.l
        Text { Layout.alignment: Qt.AlignHCenter; Layout.maximumWidth: root.width - 2 * DS.space.xxl; text: root.text; font: DS.title; color: DS.ink; elide: Text.ElideMiddle }
        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            implicitWidth: 280; implicitHeight: 4; radius: 2; color: DS.raised
            Rectangle { visible: root.part >= 0; width: 280 * Math.max(0.02, root.part); height: 4; radius: 2; color: DS.ink }
        }
        Text { Layout.alignment: Qt.AlignHCenter; text: root.count || " "; font: DS.small; color: DS.ink3 }
        DSButton { Layout.alignment: Qt.AlignHCenter; text: "Stop"; kind: "outline"; onClicked: root.stopped() }
    }
}
