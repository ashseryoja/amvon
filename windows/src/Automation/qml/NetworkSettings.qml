import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Automation

ColumnLayout {
    id: root
    property string shown: "control"
    readonly property string shownCode: (shown === "view" ? page.view : page.control).code
    spacing: DS.space.l
    NetworkPage { id: page }
    Block {
        title: "Web remote"
        Toggle { Layout.fillWidth: true; text: "Control the show from a browser"; checked: page.isOn; onToggled: page.isOn = checked }
        Field { title: "Listen on"; Choice { look: "pill"; label: "Listen on"; items: page.places; value: page.place; onPicked: v => page.place = v } }
        Field { title: "Port"; PortField { port: page.port; onPicked: p => page.port = p } }
        StateLine { words: page.state }
        WallNote { words: page.wall; onHelpWanted: a => page.helpWithFirewall(a) }
        Hint { text: "Traffic is not encrypted. Use a network you trust." }
    }
    Block {
        title: "Connect a device"
        visible: page.isRunning
        RowLayout {
            Layout.topMargin: DS.space.xs; spacing: DS.space.xl
            Rectangle {
                Layout.alignment: Qt.AlignTop
                implicitWidth: 156; implicitHeight: 156; radius: DS.radius.m; color: "#ffffff"
                Accessible.role: Accessible.Graphic; Accessible.name: "Code with the address of the web remote"
                QrCode { anchors { fill: parent; margins: DS.space.m } text: (page.addresses[0] || "") + (root.shownCode ? "#code=" + root.shownCode : "") }
            }
            ColumnLayout {
                Layout.alignment: Qt.AlignTop
                spacing: DS.space.m
                Segments { visible: page.view.isSet; items: [{ value: "control", title: "Remote control" }, { value: "view", title: "View only" }]; value: root.shown; onPicked: v => root.shown = v }
                Text { Layout.fillWidth: true; text: root.shownCode ? "Scan with a phone on the same network. The picture includes the code." : "Scan with a phone on the same network, then enter the code."; font: DS.body; color: DS.ink2; wrapMode: Text.Wrap }
                Repeater {
                    model: page.addresses
                    RowLayout {
                        id: address
                        required property string modelData
                        spacing: DS.space.xs
                        Words { text: address.modelData; font: DS.mono; color: DS.ink }
                        CopyButton { words: address.modelData; what: "address" }
                    }
                }
                RowLayout {
                    spacing: DS.space.xs
                    Words { text: "Stage view: " + (page.addresses[0] || "") + "stage"; font: DS.small; color: DS.ink3 }
                    CopyButton { words: (page.addresses[0] || "") + "stage"; what: "stage address" }
                }
            }
        }
    }
    Block {
        title: "Access"
        AccessRow { owner: page; role: "control"; access: page.control; title: "Remote control"; note: "Can change everything" }
        AccessRow { owner: page; role: "view"; access: page.view; title: "View only"; note: "Slides, timers and the stage view"; onTurnedOff: root.shown = "control" }
    }
    Block {
        title: "Paired devices"
        Text { visible: list.count === 0; Layout.preferredHeight: DS.height.row; verticalAlignment: Text.AlignVCenter; text: "None yet"; font: DS.body; color: DS.ink3 }
        Hint { visible: list.count > 0; text: "A device stays paired for 30 days after its last visit." }
        Repeater {
            id: list
            model: page.devices
            RowLayout {
                id: device
                required property string key
                required property string name
                required property string detail
                required property bool isHere
                Layout.minimumHeight: 44; spacing: DS.space.m
                Rectangle { implicitWidth: 7; implicitHeight: 7; radius: 3.5; color: device.isHere ? DS.good : DS.ink4; Accessible.role: Accessible.StaticText; Accessible.name: device.isHere ? "Connected" : "Not connected" }
                ColumnLayout {
                    spacing: 2
                    Text { Layout.fillWidth: true; text: device.name; textFormat: Text.PlainText; font: DS.body; color: DS.ink; elide: Text.ElideRight }
                    Hint { text: device.detail }
                }
                DSButton { text: "Forget"; tip: "This device will have to enter a code again"; onClicked: page.forget(device.key) }
            }
        }
        DSButton { visible: list.count > 1; text: "Forget all devices…"; kind: "danger"; onClicked: asking.ask("Forget all " + list.count + " devices?", "Everyone has to enter a code again.", "Forget all", () => page.forgetAll()) }
    }
    Ask { id: asking }
}
