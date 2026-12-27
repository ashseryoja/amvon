import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.LiveTools

/// What a timer counts, the same for a new one and for one that exists.
ColumnLayout {
    id: root
    required property TimerEdit edit
    /// For a new one: what is typed counts at once, so that Return cannot leave the last field behind.
    property bool atOnce: false
    function begin() { name.forceActiveFocus(); name.selectAll() }
    spacing: DS.space.m
    Field { title: "Name"; TextBox { id: name; Layout.preferredWidth: 260; Accessible.name: "Name"; text: root.edit.name; onTextEdited: root.edit.name = text } }
    Field { title: "Type"; Segments { items: [{ value: "countdown", title: "Countdown" }, { value: "until", title: "Time of day" }, { value: "elapsed", title: "Count up" }]; value: root.edit.type; onPicked: v => root.edit.type = v } }
    Field { visible: root.edit.type === "countdown"; title: "Length"; LengthField { label: "Length: 5:00, 1:30:00, 90s or 5m"; atOnce: root.atOnce; value: root.edit.seconds; onTaken: v => root.edit.seconds = v } }
    Field { visible: root.edit.type === "until"; title: "Counts to"; ParsedField { label: "Time of day"; placeholderText: "10:00"; atOnce: root.atOnce; write: v => Tools.timeText(v); read: s => Tools.parseTime(s); value: root.edit.seconds; onTaken: v => root.edit.seconds = v } }
    Field { visible: root.edit.type === "elapsed"; title: "Starts at"; LengthField { label: "Starts at"; atOnce: root.atOnce; value: root.edit.seconds; onTaken: v => root.edit.seconds = v } }
    OptionalLength { visible: root.edit.type === "elapsed"; title: "Has an end"; atOnce: root.atOnce; value: root.edit.to; suggested: root.edit.seconds + 1800; onTaken: v => root.edit.to = v }
    Toggle { visible: root.edit.hasEnd; Layout.fillWidth: true; text: "Keep counting past the end"; checked: root.edit.overruns; onToggled: root.edit.overruns = checked }
}
