import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.LiveTools

/// Click the card to show the timer on the screen; the buttons on it run it.
Card {
    id: root
    required property string key
    required property string name
    required property string summary
    required property string time
    required property var color
    required property string phase
    required property bool canReset
    required property bool shown
    signal edited(Item button)
    signal menuAsked
    readonly property bool runs: phase === "running"
    live: shown
    implicitHeight: parts.implicitHeight + 2 * DS.space.m
    AbstractButton {
        anchors.fill: parent
        focusPolicy: Qt.TabFocus
        Accessible.name: root.name; Accessible.description: root.shown ? "On the screen" : "Not on the screen"
        onClicked: Tools.showTimer(root.key, !root.shown)
        background: Rectangle { radius: root.radius; color: parent.hovered ? DS.hover : "transparent"; border.color: DS.line3; border.width: parent.visualFocus ? 1 : 0; Behavior on color { ColorAnimation { duration: DS.quick } } }
        Tip { text: (root.shown ? "Hide " : "Show ") + root.name + (root.shown ? " from the screen" : " on the screen"); shown: parent.hovered && !parent.down }
        TapHandler { acceptedButtons: Qt.RightButton; onTapped: root.menuAsked() }
    }
    ColumnLayout {
        id: parts
        anchors { fill: parent; leftMargin: DS.space.l; rightMargin: DS.space.l; topMargin: DS.space.m; bottomMargin: DS.space.m }
        spacing: DS.space.s
        RowLayout {
            spacing: DS.space.m
            Text { Layout.fillWidth: true; text: root.name; font: DS.strong; color: DS.ink; elide: Text.ElideRight }
            AbstractButton {
                id: change
                Layout.maximumWidth: root.width * 0.6
                focusPolicy: Qt.TabFocus
                Accessible.name: "Change " + root.name; Accessible.description: root.summary
                onClicked: root.edited(change)
                contentItem: Text { text: root.summary; font: DS.caption; color: change.hovered ? DS.ink : DS.ink3; elide: Text.ElideRight }
                background: Rectangle { anchors.fill: parent; anchors.margins: -3; radius: 5; color: "transparent"; border.color: DS.line3; border.width: change.visualFocus ? 1 : 0 }
                Tip { text: "Change the time"; shown: change.hovered && !change.down }
            }
        }
        RowLayout {
            spacing: DS.space.xs
            Text {
                Layout.fillWidth: true; Layout.preferredHeight: 36
                text: root.time || "–:––"; font: DS.digits(30); fontSizeMode: Text.HorizontalFit; minimumPixelSize: 15; verticalAlignment: Text.AlignVCenter
                color: root.color !== undefined && root.color !== null ? root.color : root.time === "" || root.phase === "idle" ? DS.ink2 : DS.ink
            }
            IconButton { visible: root.phase !== "idle"; symbol: "gobackward.60"; label: "One minute less"; onClicked: Tools.adjustTimer(root.key, -60) }
            IconButton { visible: root.phase !== "idle"; symbol: "goforward.60"; label: "One minute more"; onClicked: Tools.adjustTimer(root.key, 60) }
            IconButton { symbol: root.runs ? "pause.fill" : "play.fill"; label: (root.runs ? "Stop " : "Start ") + root.name; active: root.runs; onClicked: Tools.toggleTimer(root.key) }
            IconButton { symbol: "arrow.counterclockwise"; label: "Reset " + root.name; enabled: root.canReset; onClicked: Tools.resetTimer(root.key) }
        }
    }
}
