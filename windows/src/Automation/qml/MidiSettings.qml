import QtQuick
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.Automation

ColumnLayout {
    id: root
    spacing: DS.space.l
    MidiPage { id: page }
    WindowUndo { undo: page.undo }
    component Devices: ColumnLayout {
        id: devices
        property string title
        property var names: []
        signal toggled(string name, bool on)
        Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.alignment: Qt.AlignTop
        spacing: DS.space.xs
        SectionLabel { text: devices.title }
        Repeater { model: devices.names; Toggle { required property var modelData; Layout.fillWidth: true; text: modelData.name; checked: modelData.on; onToggled: devices.toggled(modelData.name, checked) } }
        Text { visible: devices.names.length === 0; text: "No devices are plugged in"; font: DS.small; color: DS.ink3 }
    }
    Block {
        title: "Devices"
        Toggle { Layout.fillWidth: true; text: "Use MIDI"; checked: page.isOn; onToggled: page.isOn = checked }
        StateLine { tone: "problem"; text: page.problem }
        RowLayout {
            visible: page.isOn
            Layout.topMargin: DS.space.xs; spacing: DS.space.xxl
            Devices { title: "Listen to"; names: page.inputs; onToggled: (n, on) => page.listenTo(n, on) }
            Devices { title: "Send to"; names: page.outputs; onToggled: (n, on) => page.sendTo(n, on) }
        }
        StateLine { visible: page.isOn && page.last !== ""; tone: "good"; text: page.last }
        Hint { visible: page.hasOwnPort; text: "Other programs on this computer see a port called “Amvon”." }
    }
    Block {
        title: "What notes and buttons do"
        Repeater {
            id: list
            model: page.lines
            ColumnLayout {
                id: line
                required property string key
                required property bool isOn
                required property string kind
                required property int number
                required property int channel
                required property string note
                required property string device
                required property var command
                spacing: DS.space.s
                RowLayout {
                    opacity: line.isOn ? 1 : 0.6
                    spacing: DS.space.m
                    Toggle { id: use; checked: line.isOn; Accessible.name: "Use this line"; onToggled: page.set(line.key, "isOn", checked); Tip { text: "Use this line"; shown: use.hovered } }
                    Choice { look: "pill"; label: "Message"; items: [{ value: "note", title: "Note" }, { value: "control", title: "Control" }, { value: "program", title: "Program" }]; value: line.kind; onPicked: v => page.set(line.key, "kind", v) }
                    NumberBox { small: true; label: "Number"; from: (line.kind === "program" ? 1 : 0); to: 127 + (line.kind === "program" ? 1 : 0); value: line.number + (line.kind === "program" ? 1 : 0); onChanged: v => page.set(line.key, "number", v - (line.kind === "program" ? 1 : 0)) }
                    Text { visible: line.kind === "note"; text: line.note; font: DS.small; color: DS.ink3 }
                    Choice { look: "pill"; label: "Channel"; items: [{ value: 0, title: "Any channel" }].concat(Array.from({ length: 16 }, (_, i) => ({ value: i + 1, title: "Channel " + (i + 1) }))); value: line.channel; onPicked: v => page.set(line.key, "channel", v) }
                    Item { Layout.fillWidth: true }
                    DSButton { text: page.learning === line.key ? "Press a key…" : "Learn"; kind: "outline"; enabled: page.isOn; tip: "Take the next key or button from the device. A pedal or fader acts once when it passes the middle."; onClicked: page.learn(line.key) }
                    IconButton { symbol: "trash"; label: "Delete this line"; onClicked: page.remove(line.key) }
                }
                RowLayout {
                    opacity: line.isOn ? 1 : 0.6
                    spacing: DS.space.s
                    ActionField { Layout.fillWidth: true; command: line.command; onPicked: c => page.set(line.key, "command", c) }
                    DSButton { visible: line.device !== ""; text: "Only from " + line.device; tip: "Click to accept this from any device"; onClicked: page.set(line.key, "device", "") }
                }
                Hairline { Layout.fillWidth: true; Layout.topMargin: DS.space.xs; Layout.bottomMargin: DS.space.xs }
            }
        }
        Text { visible: list.count === 0; Layout.preferredHeight: DS.height.row; verticalAlignment: Text.AlignVCenter; text: "Nothing is mapped yet"; font: DS.body; color: DS.ink3 }
        DSButton { text: "Add a line"; symbol: "plus"; kind: "outline"; onClicked: page.add() }
    }
}
