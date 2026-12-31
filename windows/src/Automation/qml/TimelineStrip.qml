import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Automation

/// A timeline drawn along the time: the ruler, slides, actions and the sound. While it plays, the strip follows the playhead.
RowLayout {
    id: root
    required property TimelinePage owner
    /// Something here was clicked: the list below takes the keys, so that the arrows and Delete go on from there.
    signal used()
    /// Points for one second. Zero means that everything fits.
    property real chosenScale: 0
    readonly property real lane: 44
    readonly property real ruler: 26
    readonly property real fit: track.width > 0 ? track.width / owner.span : 1
    readonly property real points: Math.max(chosenScale, fit)
    function zoom(by) { const old = points, from = track.contentX; chosenScale = owner.zoomed(old, by, fit); track.begin(owner.keepingMiddle(from, track.width, old, points)) }
    spacing: 0
    implicitHeight: ruler + 3 * lane + 30
    WindowKeys { keys: ["Ctrl+-", "Ctrl+="]; onPressed: k => root.zoom(k === "Ctrl+-" ? 1 / 1.6 : 1.6) }
    Connections {
        target: root.owner
        property real was: 0 // seconds
        function onLineChanged() { root.chosenScale = 0; track.contentX = 0 }
        function onPositionChanged() { track.follow(root.owner.position * root.points, was * root.points); was = root.owner.position }
        function onJumped() { was = root.owner.position; track.follow(was * root.points, -1) }
    }
    Column {
        Layout.preferredWidth: 84; Layout.alignment: Qt.AlignTop
        Item { width: 1; height: root.ruler }
        Repeater { model: ["Slides", "Actions", "Sound"]; Text { required property string modelData; x: DS.space.l; height: root.lane; verticalAlignment: Text.AlignVCenter; text: modelData; font: DS.small; color: DS.ink3 } }
        Row {
            x: DS.space.l - 7
            IconButton { symbol: "minus.magnifyingglass"; label: "Show more time"; key: Fonts.main + "−"; size: 26; enabled: root.chosenScale > 0; onClicked: root.zoom(1 / 1.6) }
            IconButton { symbol: "plus.magnifyingglass"; label: "Show more detail"; key: Fonts.main + "+"; size: 26; enabled: root.points < 400; onClicked: root.zoom(1.6) }
        }
    }
    Flickable {
        id: track
        /// Behind the cues, along what is seen.
        component Lane: Rectangle { x: track.contentX; width: track.width; height: root.lane - 4; radius: DS.radius.s; color: DS.well }
        function begin(x) { contentX = Math.max(0, Math.min(contentWidth - width, x)) }
        function follow(x, was) { const to = root.owner.following(x, was, contentX, width); if (to >= 0) begin(to) }
        Layout.fillWidth: true; Layout.fillHeight: true; Layout.rightMargin: DS.space.l
        contentWidth: Math.max(width, root.owner.span * root.points); contentHeight: height
        clip: true; boundsBehavior: Flickable.StopAtBounds; flickableDirection: Flickable.HorizontalFlick; acceptedButtons: Qt.NoButton
        ScrollBar.horizontal: SlimScrollBar { orientation: Qt.Horizontal }
        WheelHandler { acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad; onWheel: e => { if (e.modifiers & Qt.ControlModifier) { root.zoom(e.angleDelta.y > 0 ? 1.2 : 1 / 1.2); return } track.begin(track.contentX - (e.pixelDelta.x || e.pixelDelta.y || e.angleDelta.x || e.angleDelta.y)) } }
        Lane { y: root.ruler + 2 }
        Lane { y: root.ruler + root.lane + 2 }
        Lane { y: root.ruler + 2 * root.lane + 2 }
        Item { x: track.contentX; y: root.ruler; width: track.width; height: 3 * root.lane; TapHandler { onTapped: { root.owner.pickNothing(); root.used() } } }
        TimeRuler { x: track.contentX; width: track.width; height: root.ruler; from: track.contentX / root.points; perSecond: root.points; ink: DS.line2; words: DS.ink3; font: DS.caption; Accessible.role: Accessible.StaticText; Accessible.name: "Time ruler" }
        MouseArea { x: track.contentX; width: track.width; height: root.ruler; onPressed: e => root.owner.seek((x + e.x) / root.points); onPositionChanged: e => root.owner.seek((x + e.x) / root.points) }
        SoundWave { x: track.contentX; y: root.ruler + 2 * root.lane; width: track.width; height: root.lane; owner: root.owner; from: track.contentX / root.points; perSecond: root.points; ink: DS.line3 }
        Repeater {
            model: root.owner.cues
            Item {
                id: block
                required property string key
                required property real time
                required property string timeText
                required property string title
                required property string label
                required property string symbol
                required property bool isSlide
                required property var tint
                required property real room
                required property bool isChosen
                x: Math.max(0, (time + (isChosen ? root.owner.dragged : 0)) * root.points); y: root.ruler + (isSlide ? 0 : root.lane) + 4
                width: Math.max(12, Math.min(isSlide ? 1e9 : 170, room * root.points - 2)); height: root.lane - 8
                Accessible.role: Accessible.ListItem; Accessible.name: timeText + ", " + title; Accessible.selected: isChosen
                Rectangle { anchors.fill: parent; radius: DS.radius.s; color: block.isChosen ? DS.pressed : over.hovered ? DS.hover : DS.raised }
                Item {
                    anchors.fill: parent; clip: true
                    Rectangle { width: 3; height: parent.height; color: block.tint || DS.ink4; topLeftRadius: 3; bottomLeftRadius: 3 }
                    Row {
                        x: 3 + DS.space.s; anchors.verticalCenter: parent.verticalCenter; spacing: DS.space.s
                        Symbol { visible: !block.isSlide; anchors.verticalCenter: parent.verticalCenter; name: block.symbol; size: 13; color: DS.ink3 }
                        Text { anchors.verticalCenter: parent.verticalCenter; width: Math.max(0, Math.min(implicitWidth, block.width - 3 - 2 * DS.space.s - (block.isSlide ? 0 : 19))); text: block.label; font: DS.caption; color: DS.ink; elide: Text.ElideRight }
                    }
                }
                Rectangle { visible: block.isChosen; anchors.fill: parent; radius: DS.radius.s; color: "transparent"; border.color: "#ffffff"; border.width: 1.5 }
                HoverHandler { id: over }
                Tip { text: block.timeText + ": " + block.title; shown: over.hovered && !drag.active }
                // Keeps the click to itself, or the empty lane under it would take the choice away again.
                TapHandler { acceptedButtons: Qt.LeftButton; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: { root.owner.pick(block.key, point.modifiers & Qt.ControlModifier, point.modifiers & Qt.ShiftModifier); root.used() } }
                TapHandler { acceptedButtons: Qt.RightButton; onTapped: menu.at(block.key, block.isChosen) }
                DragHandler {
                    id: drag
                    property real began: 0
                    target: null; yAxis.enabled: false; dragThreshold: 3
                    onActiveChanged: { if (active) began = centroid.scenePressPosition.x; else { root.owner.drop(); root.used() } }
                    onCentroidChanged: if (active) root.owner.drag(block.key, (centroid.scenePosition.x - began) / root.points)
                }
            }
        }
        Rectangle { x: root.owner.position * root.points - 0.75; y: 12; width: 1.5; height: root.ruler + 3 * root.lane - 12; color: "#ffffff" }
        /// The time a cue lands on, while it is dragged.
        Rectangle {
            visible: root.owner.landing !== ""
            x: Math.min(root.owner.landsAt * root.points, track.contentX + track.width - width); y: 4; width: landing.implicitWidth + 12; height: 18; radius: DS.radius.s; color: "#ffffff"
            Text { id: landing; anchors.centerIn: parent; text: root.owner.landing; font: DS.figures(11); color: "#000000" }
        }
    }
    CueMenu { id: menu; owner: root.owner }
}
