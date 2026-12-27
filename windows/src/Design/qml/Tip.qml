import QtQuick
import QtQuick.Controls.Basic

/// The small explanation under the pointer. Attach by putting one inside a control: `Tip { text: "Delete"; shown: hover.hovered }`.
ToolTip {
    id: root
    property bool shown: false
    property string key
    /// Once the control was pressed the tip stays away until the pointer comes again, so it does not lie over the menu that opened.
    property bool spent: false
    readonly property Connections watch: Connections {
        target: root.parent; ignoreUnknownSignals: true
        function onPressed() { root.spent = true }
        function onHoveredChanged() { if (!root.parent.hovered) root.spent = false }
        function onExited() { root.spent = false }
    }
    visible: shown && !spent && text !== ""
    delay: 600
    padding: 0
    margins: 6
    font: DS.caption
    y: parent ? parent.height + 6 : 0
    x: parent ? Math.round((parent.width - width) / 2) : 0
    contentItem: Row {
        padding: 7; leftPadding: 9; rightPadding: 9; spacing: 8
        Text { text: root.text; font: DS.caption; color: DS.ink }
        Text { visible: root.key !== ""; text: root.key; font: DS.caption; color: DS.ink3 }
    }
    background: Rectangle { color: DS.popup; radius: 7; border.color: DS.line2 }
}
