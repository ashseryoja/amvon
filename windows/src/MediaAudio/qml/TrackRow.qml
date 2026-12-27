import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

/// A track in a list: its number, or what it is doing, its name and how long it plays.
BinCell {
    id: root
    required property string key
    required property string name
    required property string problem
    required property string sign
    required property string signTitle
    required property string length
    required property int number
    property bool selected: false
    property bool aimed: false
    /// "", "playing", "paused" or "waits": it goes on by itself later.
    property string state_
    /// Its place among the tracks that come next, from 0; −1 for none.
    property int queue: -1
    Accessible.name: name
    Accessible.selected: selected
    implicitHeight: DS.height.row
    Rectangle { anchors.fill: parent; radius: DS.radius.s; color: root.selected || root.state_ !== "" ? DS.selected : root.containsMouse ? DS.hover : "transparent" }
    RowLayout {
        anchors { fill: parent; leftMargin: DS.space.m; rightMargin: DS.space.m }
        spacing: DS.space.m
        Item {
            Layout.preferredWidth: 20; Layout.fillHeight: true
            Symbol { visible: root.state_ !== ""; anchors.centerIn: parent; name: root.state_ === "playing" ? "speaker.wave.2.fill" : "pause.fill"; size: 13; color: DS.ink }
            Text { visible: root.state_ === ""; anchors.centerIn: parent; text: root.queue >= 0 ? "+" + (root.queue + 1) : root.number; font: DS.caption; color: root.queue >= 0 ? DS.ink : DS.ink4; HoverHandler { id: onQueue } Tip { text: root.queue >= 0 ? "Plays after the current track" : ""; shown: onQueue.hovered } }
        }
        Text { Layout.fillWidth: true; text: root.name; font: DS.body; color: root.state_ !== "" || root.selected ? DS.ink : DS.ink2; elide: Text.ElideMiddle }
        Symbol { visible: root.problem !== ""; name: "exclamationmark.triangle"; size: 13; color: DS.bad; HoverHandler { id: onProblem } Tip { text: root.problem; shown: onProblem.hovered } }
        Symbol { visible: root.sign !== ""; name: root.sign; size: 13; color: DS.ink4; HoverHandler { id: onSign } Tip { text: root.signTitle; shown: onSign.hovered } }
        Text { text: root.length; font: Qt.font({ family: DS.small.family, pixelSize: DS.small.pixelSize, features: { "tnum": 1 } }); color: DS.ink3 }
    }
    Rectangle { visible: root.aimed; y: -1.5; width: parent.width; height: 2; radius: 1; color: DS.ink }
}
