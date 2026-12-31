import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

/// One of the things that play: its name, where it is, and the buttons for it.
ColumnLayout {
    id: root
    required property var lane
    property bool inspects: true
    readonly property string place: lane.layer
    readonly property bool isWeb: place === "videoInput"
    readonly property bool isSound: place === "audio"
    readonly property bool kept: { Media.bin.items.count; return !isWeb && Media.isKept(lane.key) }
    readonly property int jump: Media.settings.jump
    // In a narrow column the rarer jumps give way; they stay in the Media menu. Both widths are known in advance, so nothing is tried out while the time runs.
    readonly property bool all: width - 2 * DS.space.l >= 34 + 28 * ((isSound ? 5 : 3) + (lane.markers.length ? 1 : 0)) + (lane.length >= 3600 ? 130 : 105)
    spacing: 2
    RowLayout {
        Layout.fillWidth: true; Layout.preferredHeight: 28; Layout.topMargin: DS.space.s; Layout.leftMargin: DS.space.l; Layout.rightMargin: DS.space.m
        spacing: DS.space.m
        Symbol { Layout.preferredWidth: 14; name: root.isWeb ? "globe" : root.place === "announcements" ? "megaphone" : root.lane.kind === "audio" ? "music.note" : root.lane.kind === "image" ? "photo" : "film"; size: 13; color: DS.ink3 }
        Text { Layout.fillWidth: true; text: root.lane.name; font: DS.strong; color: DS.ink; elide: Text.ElideMiddle }
        Symbol {
            readonly property var way: Media.modes.find(m => m.value === root.lane.mode)
            visible: root.lane.mode !== "stop" && !root.isWeb && !(root.isSound && Media.dj.isOn)
            name: root.lane.mode === "loop" ? "repeat" : "text.line.first.and.arrowtriangle.forward"; size: 13; color: DS.ink3
            HoverHandler { id: onWay } Tip { text: parent.way ? parent.way.title : ""; shown: onWay.hovered }
        }
        IconButton { visible: root.inspects; opacity: root.kept ? 1 : 0; enabled: root.kept; symbol: "slider.horizontal.3"; label: "Edit “" + root.lane.name + "”"; size: 28; onClicked: Media.inspect(root.lane.key); Layout.rightMargin: -DS.space.s }
        IconButton { symbol: "xmark"; label: root.isWeb ? "Take the page off the screen" : root.place === "announcements" ? "Clear announcements" : root.lane.kind === "audio" ? "Clear audio" : "Clear media"; size: 28; onClicked: Media.clear(root.place) }
    }
    RowLayout {
        visible: root.lane.back !== ""
        Layout.fillWidth: true; Layout.leftMargin: DS.space.l; Layout.rightMargin: DS.space.m + DS.space.s; Layout.bottomMargin: DS.space.xs
        spacing: DS.space.m
        Symbol { Layout.preferredWidth: 14; name: "arrow.uturn.backward"; size: 12; color: DS.ink3 }
        Text { Layout.fillWidth: true; text: "Then “" + root.lane.back + "”"; font: DS.caption; color: DS.ink3; elide: Text.ElideMiddle }
        LinkButton { text: "Go back now"; font: DS.caption; color: DS.ink2; underlined: false; tip: "End “" + root.lane.name + "” and go on with “" + root.lane.back + "”"; onClicked: Media.goBack(root.place) }
    }
    Text { visible: root.lane.problem !== ""; Layout.fillWidth: true; Layout.leftMargin: DS.space.l; Layout.rightMargin: DS.space.l; Layout.bottomMargin: DS.space.s; text: root.lane.problem; font: DS.small; color: DS.bad; wrapMode: Text.Wrap }
    Scrubber {
        visible: root.lane.hasLength && root.lane.problem === ""
        Layout.fillWidth: true; Layout.leftMargin: DS.space.l; Layout.rightMargin: DS.space.l
        position: root.lane.position; length: root.lane.length; from: root.lane.from; to: root.lane.end; markers: root.lane.markers; names: root.lane.markerNames
        onSeek: t => Media.seek(root.place, t)
    }
    Item {
        visible: root.lane.hasLength && root.lane.problem === ""
        Layout.fillWidth: true; Layout.preferredHeight: 34; Layout.leftMargin: DS.space.l; Layout.rightMargin: DS.space.l
        readonly property font numbers: DS.digits(root.lane.length >= 3600 ? 12 : 15)
        Text { anchors { left: parent.left; verticalCenter: parent.verticalCenter } text: Media.passed(root.lane.position - root.lane.from); font: parent.numbers; color: DS.ink2; Accessible.name: "Elapsed " + text }
        Row {
            anchors.centerIn: parent
            component B: IconButton { size: 28; anchors.verticalCenter: parent.verticalCenter }
            B { visible: root.isSound && root.all; symbol: "backward.end"; label: "Previous track"; onClicked: Media.step(root.place, -1) }
            B { symbol: "gobackward.60"; label: "Back " + root.jump + " seconds"; onClicked: Media.skip(root.place, -root.jump) }
            B { size: 34; symbol: root.lane.isPlaying ? "pause.fill" : "play.fill"; label: root.lane.isPlaying ? "Pause" : "Play"; onClicked: Media.toggle(root.place) }
            B { symbol: "goforward.60"; label: "Forward " + root.jump + " seconds"; onClicked: Media.skip(root.place, root.jump) }
            B { visible: root.isSound; symbol: "forward.end"; label: "Next track"; onClicked: Media.step(root.place, 1) }
            B { visible: root.all; symbol: "forward.end.alt"; label: "Go to the last 30 seconds"; onClicked: Media.jumpToLast(root.place) }
            B { visible: root.lane.markers.length > 0; enabled: root.lane.nextMarkerName !== ""; symbol: "bookmark"; label: root.lane.nextMarkerName ? "Next marker: " + root.lane.nextMarkerName : "No more markers"; onClicked: Media.jumpToNextMarker(root.place) }
        }
        Text { anchors { right: parent.right; verticalCenter: parent.verticalCenter } text: "−" + Media.left(root.lane.remaining); font: parent.numbers; color: DS.ink2; Accessible.name: "Remaining " + text }
    }
    Item { Layout.preferredHeight: DS.space.xs }
}
