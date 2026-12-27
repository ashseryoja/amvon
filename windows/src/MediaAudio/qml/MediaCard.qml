import QtQuick
import Amvon.Design
import Amvon.MediaAudio

/// A picture, video or input in the grid.
BinCell {
    id: root
    required property var item
    required property string key
    required property string name
    required property string type
    required property string brief
    required property string problem
    required property bool isForeground
    required property string sign
    required property string signTitle
    required property string length
    property bool selected: false
    property bool live: false
    property bool aimed: false
    property bool isCurrent: false
    signal editWanted()
    Accessible.name: name
    Accessible.selected: selected
    Item {
        id: card
        width: root.width; height: Math.round(width * 9 / 16)
        Rectangle { anchors.fill: parent; radius: DS.radius.m; color: DS.bg }
        MediaThumb { id: thumb; anchors.fill: parent; item: root.item; corner: DS.radius.m; opacity: root.problem ? 0.6 : 1 }
        Symbol { visible: !thumb.hasPicture && !feed.active; anchors.centerIn: parent; name: root.type === "input" ? "video" : root.type === "image" ? "photo" : "film"; size: 20; color: DS.ink4 }
        Loader { id: feed; anchors.fill: parent; active: root.type === "input" && root.live; sourceComponent: RoundFeed { input: root.key } }
        Rectangle { anchors.fill: parent; radius: DS.radius.m; color: "transparent"; border.color: root.live ? DS.live : root.selected ? "#ffffff" : DS.line; border.width: root.live || root.selected ? 2 : 1 }
        // On air and selected: both are seen.
        Rectangle { visible: root.live && root.selected; anchors { fill: parent; margins: 2 } radius: DS.radius.m - 2; color: "transparent"; border.color: "#ffffff" }
        Row {
            x: 6; y: 6; spacing: 3
            Sign { visible: root.problem !== ""; symbol: root.brief === "Missing" ? "questionmark.folder" : "exclamationmark.triangle"; label: root.problem; ink: DS.bad }
            Sign { visible: root.isForeground; symbol: "square.3.layers.3d.top.filled"; label: "Foreground: takes the words off screen" }
        }
        Sign { id: edit; visible: root.containsMouse || hovered; anchors { right: parent.right; top: parent.top; margins: 6 } symbol: "slider.horizontal.3"; label: "Edit “" + root.name + "”"; TapHandler { onTapped: root.editWanted() } }
        Sign { visible: root.sign !== ""; anchors { left: parent.left; bottom: parent.bottom; margins: 6 } symbol: root.sign; label: root.signTitle }
        Rectangle {
            visible: root.length !== ""; anchors { right: parent.right; bottom: parent.bottom; margins: 6 }
            width: time.implicitWidth + 12; height: 18; radius: 9; color: Qt.rgba(0, 0, 0, 0.6)
            Text { id: time; anchors.centerIn: parent; text: root.length; font: Qt.font({ family: DS.caption.family, pixelSize: DS.caption.pixelSize, features: { "tnum": 1 } }); color: DS.ink }
        }
    }
    Text { anchors { top: card.bottom; topMargin: 5 } width: root.width; text: root.name; font: DS.caption; color: root.live || root.selected ? DS.ink : DS.ink3; elide: Text.ElideMiddle }
    Rectangle { visible: root.isCurrent && !root.selected; anchors.fill: card; radius: DS.radius.m; color: "transparent"; border.color: DS.line3 }
    Rectangle { visible: root.aimed; x: -5; width: 2; height: card.height; radius: 1; color: DS.ink }
    Tip { text: root.name; shown: root.containsMouse && !root.pressed && !edit.hovered }
}
