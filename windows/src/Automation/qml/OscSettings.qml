import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Automation

ColumnLayout {
    id: root
    spacing: DS.space.l
    OscPage { id: page }
    Block {
        title: "Receive OSC"
        Toggle { Layout.fillWidth: true; text: "Listen to lighting desks and show controllers"; checked: page.isOn; onToggled: page.isOn = checked }
        Field { title: "Listen on"; Choice { label: "Listen on"; items: page.places; value: page.place; onPicked: v => page.place = v } }
        Field { title: "Port"; PortField { port: page.port; onPicked: p => page.port = p } }
        StateLine { words: page.state }
        WallNote { words: page.wall; onHelpWanted: a => page.helpWithFirewall(a) }
        Hint { visible: page.last !== ""; text: "Last: " + page.last }
        StateLine { tone: "problem"; text: page.problem }
    }
    Block {
        title: "Who may send"
        Hint { text: "OSC has no password. Only these addresses are heard." }
        Repeater {
            model: page.allowed
            Field { id: one; required property string modelData; title: modelData === "127.0.0.1" ? "This computer (127.0.0.1)" : modelData; IconButton { symbol: "minus.circle"; label: "Remove " + one.modelData; onClicked: page.disallow(one.modelData) } }
        }
        Text { visible: page.allowed.length === 0; Layout.preferredHeight: DS.height.row; verticalAlignment: Text.AlignVCenter; text: "Nobody. Add the address of a device to hear it."; font: DS.body; color: DS.ink3 }
        RowLayout {
            spacing: DS.space.m
            TextBox { id: address; Layout.preferredWidth: 276; placeholderText: "Address, such as 192.168.1.20"; Accessible.name: "Address"; onAccepted: root.add() }
            DSButton { text: "Add"; kind: "outline"; enabled: page.isAddress(address.text); onClicked: root.add() }
        }
    }
    function add() { if (page.allow(address.text)) address.text = "" }
    ColumnLayout {
        spacing: DS.space.m
        AbstractButton {
            id: fold
            property bool isOpen: false
            implicitHeight: DS.height.control; implicitWidth: head.implicitWidth
            focusPolicy: Qt.TabFocus
            Accessible.name: "What can be sent"; Accessible.description: isOpen ? "Open" : "Closed"
            onClicked: isOpen = !isOpen
            contentItem: Row {
                id: head
                spacing: DS.space.s
                Text { anchors.verticalCenter: parent.verticalCenter; text: "What can be sent"; font: DS.body; color: fold.visualFocus || fold.hovered ? DS.ink : DS.ink2 }
                Symbol { anchors.verticalCenter: parent.verticalCenter; name: "chevron.right"; size: 11; color: DS.ink3; rotation: fold.isOpen ? 90 : 0; Behavior on rotation { NumberAnimation { duration: DS.base; easing.type: Easing.OutCubic } } }
            }
        }
        GridLayout {
            visible: fold.isOpen
            columns: 2; columnSpacing: DS.space.xl; rowSpacing: DS.space.m; flow: GridLayout.TopToBottom; rows: page.examples.length
            Repeater { model: page.examples; Words { required property var modelData; text: modelData.address; font: DS.mono; color: DS.ink } }
            Repeater { model: page.examples; Text { required property var modelData; Layout.fillWidth: true; text: modelData.what; font: DS.small; color: DS.ink3 } }
        }
    }
}
