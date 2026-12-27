import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.LiveTools

/// Appears in the bar only when something went wrong.
Item {
    id: root
    readonly property int count: Tools.problems.count
    readonly property bool useful: count > 0
    visible: useful
    implicitWidth: count > 0 ? badge.implicitWidth : 0; implicitHeight: DS.height.control
    onCountChanged: if (count === 0) list.close()
    AbstractButton {
        id: badge
        implicitHeight: DS.height.control; implicitWidth: face.implicitWidth + 24
        focusPolicy: Qt.TabFocus
        Accessible.name: root.count === 1 ? "1 problem" : root.count + " problems"
        onClicked: list.open()
        contentItem: Item {
            Row {
                id: face
                anchors.centerIn: parent; spacing: DS.space.s
                Symbol { anchors.verticalCenter: parent.verticalCenter; name: "exclamationmark.triangle"; size: 15; color: DS.warn }
                Text { anchors.verticalCenter: parent.verticalCenter; text: root.count; font: DS.strong; color: DS.warn }
            }
        }
        background: Rectangle { radius: height / 2; color: badge.down ? DS.pressed : badge.hovered ? DS.hover : "transparent"; border.color: badge.visualFocus ? DS.line3 : DS.line2 }
        Tip { text: root.count === 1 ? Tools.problems.first : root.count + " things went wrong"; shown: badge.hovered && !list.visible }
        Popover {
            id: list
            padding: 0
            contentItem: ColumnLayout {
                spacing: 0
                PanelHeader { Layout.preferredWidth: 340; title: "Needs attention"; DSButton { text: "Dismiss all"; onClicked: { list.close(); Tools.problems.dismissAll() } } }
                ListView {
                    id: view
                    Layout.fillWidth: true; Layout.preferredHeight: Math.min(360, contentHeight + bottomMargin); Layout.leftMargin: DS.space.l; Layout.rightMargin: DS.space.l
                    model: Tools.problems; clip: true; spacing: DS.space.l; bottomMargin: DS.space.l
                    boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
                    ScrollBar.vertical: SlimScrollBar {}
                    WheelScroll { flickable: view }
                    delegate: ColumnLayout {
                        id: line
                        required property int index
                        required property string problemID
                        required property string title
                        required property string detail
                        required property string macroID
                        required property string macroName
                        width: view.width; spacing: DS.space.xs
                        Hairline { visible: line.index > 0; Layout.fillWidth: true; Layout.bottomMargin: DS.space.m }
                        RowLayout {
                            Text { Layout.fillWidth: true; text: line.title; font: DS.strong; color: DS.ink; wrapMode: Text.Wrap }
                            IconButton { Layout.alignment: Qt.AlignTop; symbol: "xmark"; label: "Dismiss"; onClicked: Tools.problems.dismiss(line.problemID) }
                        }
                        Text { Layout.fillWidth: true; text: line.detail; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap }
                        DSButton { visible: line.macroID !== ""; Layout.topMargin: DS.space.xs; text: "Create this macro"; kind: "outline"; onClicked: { list.close(); Tools.createMissing(line.macroID, line.macroName) } }
                    }
                }
            }
        }
    }
}
