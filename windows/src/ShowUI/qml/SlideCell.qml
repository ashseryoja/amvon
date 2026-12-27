import QtQuick
import Amvon.Design
import Amvon.Render

/// A slide in the grid or in the text view: picture or words, the colour of its group, number, name, label, signs and key.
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
    required property bool closes
    required property string label
    required property color labelColor
    required property string hotKey
    required property bool isOn
    required property var signs
    required property string words
    required property bool picked
    required property bool live
    required property bool announced
    required property bool typed
    required property int mark
    required property string spoken
    required property Item board
    readonly property bool onAir: live || announced
    readonly property int column: index % board.columns
    width: board.pitch; height: board.rowHeight
    Accessible.role: Accessible.Button
    Accessible.name: spoken
    Accessible.selected: picked
    Accessible.selectable: true
    Accessible.onPressAction: board.showRow(index)

    Item {
        id: cell
        x: root.board.margin + root.column * (root.board.cell + root.board.gap - root.board.pitch)
        width: root.board.cell
        Rectangle { id: card; opacity: root.isOn ? 1 : 0.32; width: parent.width; height: root.board.isText ? root.board.wordsHeight : Math.round(width / root.shape); radius: DS.radius.m; color: root.board.isText ? DS.card : DS.bg }
        Loader {
            width: card.width; height: card.height; opacity: root.isOn ? 1 : 0.32
            sourceComponent: root.board.isText ? wordsPart : root.symbol ? signPart : picturePart
        }
        Component { id: picturePart; SlideThumbnail { slide: root.picture; radius: DS.radius.m; live: root.counting } }
        Component { id: signPart; Item { Symbol { anchors.centerIn: parent; name: root.symbol; size: 22; color: DS.ink3 } } }
        Component {
            id: wordsPart
            Item {
                Text { x: DS.space.l; y: DS.space.l; width: parent.width - 2 * DS.space.l; text: root.words; font: DS.text(14); color: DS.ink; wrapMode: Text.Wrap; maximumLineCount: 7; elide: Text.ElideRight; lineHeightMode: Text.FixedHeight; lineHeight: root.board.wordsLine; textFormat: Text.PlainText }
            }
        }
        Rectangle { visible: root.mark === 3; anchors.fill: card; radius: DS.radius.m; color: DS.pressed }
        Rectangle { anchors.fill: card; radius: DS.radius.m; color: "transparent"; border.color: root.onAir ? DS.live : root.picked ? "#ffffff" : root.typed ? DS.line3 : DS.line; border.width: root.onAir || root.picked || root.typed ? 2 : 1 }
        // On air and selected at once: red outside, white inside.
        Rectangle { visible: root.onAir && root.picked; anchors.fill: card; anchors.margins: 2; radius: DS.radius.m - 2; color: "transparent"; border.color: "#ffffff" }
        Loader {
            // Words begin at the top left, so in the text view the sign moves out of their way.
            active: root.onAir || !root.isOn
            x: root.board.isText ? card.width - width - DS.space.s : DS.space.s; y: root.board.isText ? card.height - height - DS.space.s : DS.space.s
            sourceComponent: Row {
                spacing: DS.space.m
                CornerTag { visible: root.live; symbol: "dot.radiowaves.left.and.right"; color: DS.live }
                CornerTag { visible: root.announced; symbol: "megaphone.fill"; color: DS.live }
                CornerTag { visible: !root.isOn; symbol: "eye.slash"; color: DS.pressed }
            }
        }
        // One thread of colour runs under all slides of a group.
        Rectangle {
            y: card.height + DS.space.s; height: 3; color: root.groupColor
            width: cell.width + (root.closes || root.column === root.board.columns - 1 ? 0 : root.board.gap)
            topLeftRadius: root.opens ? 1.5 : 0; bottomLeftRadius: topLeftRadius; topRightRadius: root.closes ? 1.5 : 0; bottomRightRadius: topRightRadius
        }
        Item {
            y: card.height + 2 * DS.space.s + 3; width: parent.width; height: 20
            Text { id: count; anchors.verticalCenter: parent.verticalCenter; text: root.number; font: DS.caption; color: root.onAir ? DS.live : DS.ink3 }
            Text { id: group; visible: root.opens && root.groupName !== ""; anchors.verticalCenter: parent.verticalCenter; x: count.width + DS.space.s; width: Math.max(0, Math.min(implicitWidth, tail.x - x - DS.space.s - (chip.active ? chip.width + DS.space.s : 0))); text: root.groupName; font: DS.caption; color: DS.ink2; elide: Text.ElideRight }
            Loader { id: chip; active: root.label !== ""; anchors.verticalCenter: parent.verticalCenter; x: (group.visible ? group.x + group.width : count.width) + DS.space.s; sourceComponent: SlideLabel { text: root.label; dot: root.labelColor; longest: Math.max(24, tail.x - count.width - 2 * DS.space.s) } }
            Row {
                id: tail
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                spacing: DS.space.s
                Loader { active: root.signs.length > 0; visible: active; anchors.verticalCenter: parent.verticalCenter; sourceComponent: SlideSigns { signs: root.signs; board: root.board } }
                Loader { active: root.hotKey !== ""; visible: active; anchors.verticalCenter: parent.verticalCenter; sourceComponent: KeyBadge { key: root.hotKey } }
            }
        }
        Rectangle { visible: root.mark === 1 || root.mark === 2; x: root.mark === 1 ? -8.5 : cell.width + 5.5; width: 3; radius: 1.5; height: card.height + DS.space.s + 3; color: DS.ink }
    }
}
