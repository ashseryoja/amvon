import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Automation

/// One of the two ways in: its code or password.
RowLayout {
    id: root
    required property NetworkPage owner
    required property string role
    required property var access
    required property string title
    required property string note
    signal turnedOff()
    Layout.fillWidth: true; Layout.minimumHeight: 44
    spacing: DS.space.s
    ColumnLayout {
        spacing: 2
        Text { Layout.fillWidth: true; text: root.title; font: DS.body; color: DS.ink; elide: Text.ElideRight }
        Hint { text: root.note }
    }
    Words { visible: root.access.code !== ""; text: root.access.code; font.family: DS.mono.family; font.pixelSize: 16; font.weight: Font.Medium; color: DS.ink }
    CopyButton { visible: root.access.code !== ""; words: root.access.code; what: "code" }
    Text { visible: root.access.code === ""; text: root.access.state; font: DS.small; color: DS.ink3 }
    DSButton { text: root.access.isSet ? "New code" : "Make a code"; kind: "outline"; enabled: !root.access.isMaking; tip: "Shown until Amvon quits. Devices that are already paired stay connected."; onClicked: root.owner.newCode(root.role) }
    IconButton {
        id: more
        symbol: "ellipsis"; label: "More for " + root.title.toLowerCase()
        onClicked: menu.popup(more, 0, more.height + 4)
        DSMenu {
            id: menu
            DSMenuItem { text: "Use a password…"; symbol: "key"; onTriggered: { field.text = ""; asking.open() } }
            DSMenuItem { text: "Turn off"; symbol: "xmark.circle"; enabled: root.role === "view" && root.access.isSet; onTriggered: { root.owner.turnOff(root.role); root.turnedOff() } }
        }
        Popover {
            id: asking
            width: 300
            onOpened: field.forceActiveFocus()
            function save() { if (root.owner.setPassword(root.role, field.text)) { field.text = ""; close() } }
            contentItem: ColumnLayout {
                spacing: DS.space.l
                SectionLabel { text: "Password instead of a code" }
                TextBox { id: field; Layout.fillWidth: true; echoMode: TextInput.Password; placeholderText: "At least 8 characters"; Accessible.name: "Password"; onAccepted: asking.save() }
                RowLayout {
                    spacing: DS.space.m
                    Item { Layout.fillWidth: true }
                    DSButton { text: "Cancel"; onClicked: asking.close() }
                    DSButton { text: "Set password"; kind: "primary"; enabled: field.text.length >= 8; onClicked: asking.save() }
                }
            }
        }
    }
}
