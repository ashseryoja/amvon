import QtQuick
import Amvon.Design
import Amvon.Render

/// A slide in the list.
Item {
    id: root
    required property int index
    required property int number
    required property var picture
    required property real shape
    required property string symbol
    required property bool counting
    required property string groupName
    required property color groupColor
    required property bool opens
    required property string label
    required property color labelColor
    required property string hotKey
    required property bool isOn
    required property var signs
    required property string words
    required property bool picked
    required property bool live
    required property bool announced
    required property int mark
    required property string spoken
    required property Item board
    readonly property bool onAir: live || announced
    readonly property real strength: isOn ? 1 : 0.4
    width: board.pitch; height: board.rowHeight
    Accessible.role: Accessible.Button
    Accessible.name: spoken
    Accessible.selected: picked
    Accessible.selectable: true
    Accessible.onPressAction: board.showRow(index)

    Rectangle {
        x: root.board.margin; width: root.board.cell; height: root.board.rowHeight - 2
        radius: DS.radius.m
        color: root.mark === 3 ? DS.pressed : root.picked ? DS.selected : root.onAir ? Qt.rgba(DS.live.r, DS.live.g, DS.live.b, 0.14) : "transparent"
        Text { opacity: root.strength; x: DS.space.l; width: 26; anchors.verticalCenter: parent.verticalCenter; horizontalAlignment: Text.AlignRight; text: root.number; font: DS.caption; color: root.onAir ? DS.live : DS.ink3 }
        Rectangle { opacity: root.strength; x: 2 * DS.space.l + 26; y: 4; width: 3; height: parent.height - 8; radius: 1.5; color: root.groupColor }
        Item {
            id: picture
            opacity: root.strength
            x: root.board.lead; anchors.verticalCenter: parent.verticalCenter; width: height * 16 / 9; height: root.board.pictureHeight
            Rectangle { anchors.fill: parent; radius: DS.radius.s; color: DS.bg }
            Loader {
                readonly property real wide: Math.min(parent.width, parent.height * root.shape)
                anchors.centerIn: parent; width: wide; height: wide / root.shape
                sourceComponent: root.symbol ? signPart : picturePart
            }
            Component { id: picturePart; SlideThumbnail { slide: root.picture; radius: DS.radius.s; live: root.counting } }
            Component { id: signPart; Item { Symbol { anchors.centerIn: parent; name: root.symbol; size: 18; color: DS.ink3 } } }
            Rectangle { anchors.fill: parent; radius: DS.radius.s; color: "transparent"; border.color: root.onAir ? DS.live : DS.line; border.width: root.onAir ? 2 : 1 }
        }
        Column {
            opacity: root.strength
            x: picture.x + picture.width + DS.space.l; width: tail.x - x - DS.space.l; anchors.verticalCenter: parent.verticalCenter; spacing: 3
            Text { visible: root.opens && text !== ""; width: parent.width; text: root.groupName; font: DS.caption; color: DS.ink3; elide: Text.ElideRight }
            Text { width: parent.width; text: root.words ? root.words.replace(/\n/g, " / ") : "No text"; font: DS.body; color: root.words ? DS.ink : DS.ink4; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight; textFormat: Text.PlainText }
        }
        Row {
            id: tail
            anchors { right: parent.right; rightMargin: DS.space.l; verticalCenter: parent.verticalCenter }
            spacing: DS.space.l
            Symbol { visible: !root.isOn; anchors.verticalCenter: parent.verticalCenter; name: "eye.slash"; size: 15; color: DS.ink3 }
            Loader { active: root.label !== ""; visible: active; opacity: root.strength; anchors.verticalCenter: parent.verticalCenter; sourceComponent: SlideLabel { text: root.label; dot: root.labelColor } }
            Loader { active: root.signs.length > 0; visible: active; opacity: root.strength; anchors.verticalCenter: parent.verticalCenter; sourceComponent: SlideSigns { signs: root.signs; board: root.board } }
            Item { opacity: root.strength; width: 24; height: 16; anchors.verticalCenter: parent.verticalCenter; Loader { active: root.hotKey !== ""; anchors.centerIn: parent; sourceComponent: KeyBadge { key: root.hotKey } } }
        }
    }
    Rectangle { visible: root.mark === 1 || root.mark === 2; x: root.board.margin; y: root.mark === 1 ? -1 : root.board.rowHeight - 1; width: root.board.cell; height: 2; radius: 1; color: DS.ink; z: 1 }
}
