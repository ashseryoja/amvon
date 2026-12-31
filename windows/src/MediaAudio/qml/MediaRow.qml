import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

/// A picture, video or input in the list.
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
    required property string size
    property bool selected: false
    property bool live: false
    property bool aimed: false
    Accessible.name: name
    Accessible.selected: selected
    implicitHeight: DS.height.row
    Rectangle { id: back; anchors.fill: parent; radius: DS.radius.s; color: root.selected ? DS.selected : root.containsMouse ? DS.hover : "transparent" }
    RowLayout {
        anchors { fill: parent; leftMargin: DS.space.m; rightMargin: DS.space.m }
        spacing: DS.space.l
        Item {
            Layout.preferredWidth: 44; Layout.preferredHeight: 25
            Rectangle { anchors.fill: parent; radius: DS.radius.s / 2; color: DS.bg }
            MediaThumb { id: thumb; anchors.fill: parent; item: root.item; corner: DS.radius.s / 2 }
            Symbol { visible: !thumb.hasPicture; anchors.centerIn: parent; name: root.type === "input" ? "video" : root.type === "image" ? "photo" : "film"; size: 14; color: DS.ink4 }
        }
        Text { Layout.fillWidth: true; Layout.maximumWidth: Math.ceil(implicitWidth); text: root.name; font: DS.body; color: root.selected ? DS.ink : DS.ink2; elide: Text.ElideMiddle }
        Text { visible: text !== ""; text: root.brief; font: DS.caption; color: DS.bad; HoverHandler { id: over } Tip { text: root.problem; shown: over.hovered } }
        Item { Layout.fillWidth: true }
        Chip { visible: root.live; text: "On screen"; dot: DS.live }
        Text { visible: root.isForeground && root.width > 380; text: "Instead of the words"; font: DS.caption; color: DS.ink3 }
        Text { visible: root.width > 460; Layout.preferredWidth: 84; horizontalAlignment: Text.AlignRight; text: root.size; font: DS.caption; color: DS.ink4 }
        Symbol { opacity: root.sign ? 1 : 0; name: root.sign || "repeat"; size: 13; color: DS.ink4; HoverHandler { id: onSign } Tip { text: root.sign ? root.signTitle : ""; shown: onSign.hovered } }
        Text { Layout.preferredWidth: 46; horizontalAlignment: Text.AlignRight; text: root.length; font: Qt.font({ family: DS.small.family, pixelSize: DS.small.pixelSize, features: { "tnum": 1 } }); color: DS.ink3 }
    }
    Rectangle { visible: root.aimed; y: -1.5; width: parent.width; height: 2; radius: 1; color: DS.ink }
}
