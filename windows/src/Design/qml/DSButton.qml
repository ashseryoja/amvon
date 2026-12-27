import QtQuick
import QtQuick.Controls.Basic

/// A button with words. `kind`: primary (one per view, white), plain (everything else), outline (beside a primary), danger (destroys), live (puts something on air).
AbstractButton {
    id: root
    property string kind: "plain"
    property string symbol
    /// A round mark before the words, for a state.
    property color dot: "transparent"
    property string tip
    property string key
    implicitHeight: DS.height.control
    implicitWidth: Math.max(DS.height.control, row.implicitWidth + 28)
    opacity: enabled ? 1 : 0.35
    font: DS.strong
    focusPolicy: Qt.TabFocus
    readonly property color inkColor: kind === "primary" ? "#000000" : kind === "danger" ? DS.bad : DS.ink
    contentItem: Item {
        implicitWidth: row.implicitWidth
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 7
            Rectangle { visible: root.dot.a > 0; anchors.verticalCenter: parent.verticalCenter; width: 7; height: 7; radius: 3.5; color: root.dot }
            Symbol { visible: root.symbol !== ""; anchors.verticalCenter: parent.verticalCenter; name: root.symbol; size: 14; color: root.inkColor }
            Text { visible: root.text !== ""; anchors.verticalCenter: parent.verticalCenter; text: root.text; font: root.font; color: root.inkColor }
        }
    }
    background: Rectangle {
        radius: height / 2
        color: root.kind === "primary" ? DS.white(root.down ? 0.75 : root.hovered ? 0.9 : 1)
             : root.kind === "live" ? Qt.rgba(DS.live.r, DS.live.g, DS.live.b, root.down ? 0.75 : root.hovered ? 0.9 : 1)
             : root.down ? DS.pressed : root.hovered ? DS.hover : "transparent"
        border.color: root.visualFocus ? DS.line3 : DS.line2
        border.width: root.kind === "outline" || root.visualFocus ? 1 : 0
        Behavior on color { ColorAnimation { duration: DS.quick } }
    }
    Tip { text: root.tip; key: root.key; shown: root.hovered && !root.down }
}
