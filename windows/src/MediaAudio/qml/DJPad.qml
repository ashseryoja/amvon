import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

/// One playlist as a large button.
BinCell {
    id: root
    required property int index
    required property string key
    required property string name
    required property string symbol
    /// "on", "waits" or nothing.
    required property string state_
    required property string detail
    required property string lost
    required property string shortcut
    required property string hint
    required property string says
    property bool isCurrent: false
    readonly property bool on: state_ === "on"
    readonly property var lane: Media.audio
    height: 58
    Accessible.role: Accessible.Button
    Accessible.name: name
    Accessible.description: says
    onPicked: Media.dj.press(key)
    onDragged: from => Media.dj.tracks.dragPlaylist(key, from)
    Card { anchors.fill: parent; live: root.on }
    Rectangle { anchors.fill: parent; radius: DS.radius.m; color: root.pressed ? DS.hover : root.containsMouse ? DS.card : "transparent"; border.color: DS.line3; border.width: drops.containsDrag || root.isCurrent ? 1 : 0 }
    RowLayout {
        anchors { fill: parent; leftMargin: DS.space.l; rightMargin: DS.space.m }
        spacing: DS.space.l
        Symbol { Layout.preferredWidth: 18; name: root.symbol; size: 17; color: root.state_ !== "" ? DS.ink : DS.ink3 }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3
            Text { Layout.fillWidth: true; text: root.name; font: DS.strong; color: DS.ink; elide: Text.ElideRight }
            RowLayout {
                spacing: DS.space.m
                Text { Layout.fillWidth: true; text: root.on ? root.lane.name : root.detail; font: DS.small; color: root.state_ !== "" ? DS.ink2 : DS.ink3; elide: root.on ? Text.ElideMiddle : Text.ElideRight }
                Text { visible: root.on; text: !root.on ? "" : root.lane.isPaused ? "Paused" : "−" + Media.left(root.lane.remaining); font: Qt.font({ family: DS.small.family, pixelSize: DS.small.pixelSize, features: { "tnum": 1 } }); color: DS.ink2 }
            }
        }
        Symbol { visible: root.lost !== ""; name: "exclamationmark.triangle"; size: 13; color: DS.bad; HoverHandler { id: onLost } Tip { text: root.lost; shown: onLost.hovered } }
        Rectangle { visible: root.shortcut !== ""; implicitWidth: keys.implicitWidth + 14; implicitHeight: DS.height.chip; radius: DS.radius.s; color: DS.raised; Text { id: keys; anchors.centerIn: parent; text: root.shortcut; font: DS.caption; color: DS.ink2 } }
        IconButton { id: more; symbol: "chevron.right"; label: "Tracks and rules of “" + root.name + "”"; size: 28; Layout.leftMargin: -DS.space.s; onClicked: Media.dj.show(root.key) }
    }
    // How far the track has come.
    Item {
        visible: root.on
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: DS.space.l; rightMargin: DS.space.l; bottomMargin: 5 }
        height: 2; clip: true
        readonly property real part: !root.on || root.lane.end <= root.lane.from ? 0 : Math.max(0, Math.min(1, (root.lane.position - root.lane.from) / (root.lane.end - root.lane.from)))
        Rectangle { width: parent.width * parent.part; height: 2; color: DS.ink }
    }
    Tip { text: root.hint; shown: root.containsMouse && !root.pressed && !more.hovered }
    DropArea {
        id: drops
        property string what
        anchors.fill: parent
        onEntered: d => { what = Media.dj.tracks.accepts(d.formats); if (what === "") d.accepted = false }
        onDropped: d => { if (Media.dj.tracks.dropOn(root.key, what, d.urls)) d.accept(Qt.CopyAction) }
    }
}
