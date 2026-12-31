import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Automation

/// A MIDI message made by hand.
ScrollColumn {
    id: root
    required property ActionList owner
    property string kind: "note"
    property int channel: 1
    property int number: 60
    property int value: 100
    property bool isWrong: false
    inset: DS.space.l; spacing: DS.space.m
    function useBytes() { isWrong = !owner.pickBytes(bytes.text) }
    Block {
        title: "Send MIDI"
        Field { title: "Message"; Choice { look: "pill"; label: "Message"; items: [{ value: "note", title: "Note" }, { value: "noteOff", title: "Release note" }, { value: "control", title: "Control" }, { value: "program", title: "Program" }]; value: root.kind; onPicked: v => root.kind = v } }
        Field { title: "Channel"; NumberBox { small: true; label: "Channel"; from: 1; to: 16; value: root.channel; onChanged: v => root.channel = v } }
        Field { title: root.kind === "program" ? "Program" : root.kind === "control" ? "Control" : "Note " + root.owner.noteName(root.number); NumberBox { small: true; label: "Number"; from: (root.kind === "program" ? 1 : 0); to: 127 + (root.kind === "program" ? 1 : 0); value: root.number + (root.kind === "program" ? 1 : 0); onChanged: v => root.number = v - (root.kind === "program" ? 1 : 0) } }
        Field { visible: root.kind === "note" || root.kind === "control"; title: root.kind === "note" ? "Velocity" : "Value"; NumberBox { small: true; label: "Value"; from: 0; to: 127; value: root.value; onChanged: v => root.value = v } }
        DSButton { text: "Use this message"; kind: "outline"; onClicked: root.owner.pickMidi(root.kind, root.channel, root.number, root.value) }
        TextBox { id: bytes; Layout.fillWidth: true; Layout.topMargin: DS.space.m; font: DS.mono; placeholderText: "Or bytes, such as 90 3C 7F"; Accessible.name: "Bytes"; isWrong: root.isWrong; onTextEdited: root.isWrong = false; onAccepted: root.useBytes() }
        DSButton { text: "Use these bytes"; kind: "outline"; enabled: bytes.text !== ""; onClicked: root.useBytes() }
        StateLine { visible: root.isWrong; tone: "problem"; text: "These bytes are not a MIDI message." }
    }
}
