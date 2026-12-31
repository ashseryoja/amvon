import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// Asked before an output covers the display the operator works on. Closing it without an answer keeps the display free.
Item {
    id: root
    property string display
    signal answered(string answer)
    property bool isDone: false
    function say(a) { if (isDone) return; isDone = true; question.close(); answered(a) }
    anchors.fill: parent
    Component.onCompleted: question.open()
    Modal {
        id: question
        width: 420
        parent: root
        onClosed: root.say("free")
        ColumnLayout {
            width: parent.width
            spacing: DS.space.m
            Text { Layout.fillWidth: true; Layout.topMargin: DS.space.xxl; Layout.leftMargin: DS.space.xxl; Layout.rightMargin: DS.space.xxl; text: "Cover “" + root.display + "”?"; font: DS.display(14); color: DS.ink; wrapMode: Text.Wrap }
            Text { Layout.fillWidth: true; Layout.leftMargin: DS.space.xxl; Layout.rightMargin: DS.space.xxl; text: "An output is assigned to the display you are working on. It would hide Amvon until you press Esc."; font: DS.body; color: DS.ink3; wrapMode: Text.Wrap }
        }
        spreads: true
        footer: [
            DSButton { text: "Keep it free"; kind: "primary"; focus: true; onClicked: root.say("free"); Keys.onReturnPressed: click(); Keys.onEnterPressed: click() },
            DSButton { text: "Use a window"; kind: "outline"; onClicked: root.say("window"); Keys.onReturnPressed: click(); Keys.onEnterPressed: click() },
            DSButton { text: "Cover it"; kind: "danger"; onClicked: root.say("cover"); Keys.onReturnPressed: click(); Keys.onEnterPressed: click() },
            Item { Layout.fillWidth: true }
        ]
    }
}
