import QtQuick
import Amvon.Design
import Amvon.Interchange

BibleRows {
    id: root
    inset: DS.space.m
    model: Bible.verses
    cacheBuffer: 400
    Accessible.role: Accessible.List; Accessible.name: "Verses"
    Connections { target: Bible; function onRevealVerse(row) { if (row === 0) root.toTop(); else root.reveal(row) } }
    delegate: Item {
        id: row
        required property int number
        required property string label
        required property string words
        required property bool chosen
        required property bool live
        required property string part
        required property bool picked
        width: root.rowWidth; height: Math.max(text.implicitHeight - 3, 18) + 2 * DS.space.m + 2
        Accessible.role: Accessible.ListItem; Accessible.name: label + ". " + words; Accessible.selected: chosen
        Accessible.description: [Bible.gathering && picked ? "Gathered" : "", live ? "On the screen" : ""].filter(t => t).join(", ")
        Accessible.onPressAction: { Bible.chooseVerse(number); if (Bible.gathering) Bible.pick(); else Bible.show() }
        Rectangle { anchors { fill: parent; topMargin: 1; bottomMargin: 1 } radius: DS.radius.s; color: DS.selected; visible: row.chosen }
        Rectangle { visible: row.live; x: 0; y: 1 + DS.space.s; width: 3; height: parent.height - 2 * y; radius: 1.5; color: DS.live }
        // The mark and the part have places of their own, so the lines of the text never break anew and nothing below moves.
        Tick { visible: Bible.gathering; x: DS.space.m - 2; y: 1 + DS.space.m + 1; on: row.picked }
        Text { id: number; anchors { right: text.left; rightMargin: DS.space.l; baseline: text.baseline } text: row.label; font: Qt.font({ family: DS.small.family, pixelSize: DS.small.pixelSize, features: { "tnum": 1 } }); color: row.live ? DS.live : row.chosen ? DS.ink : DS.ink3 }
        Text { visible: row.part !== ""; anchors { right: number.right; top: number.top; topMargin: 19 } text: row.part; font: DS.caption; color: DS.live }
        Text { id: text; x: DS.space.m + Math.max(42, 18 + number.implicitWidth) + DS.space.l; y: DS.space.m - 1; width: parent.width - x - DS.space.m; text: row.words; font: DS.text(15); lineHeight: 22; lineHeightMode: Text.FixedHeight; wrapMode: Text.Wrap; color: row.chosen || row.live ? DS.ink : DS.ink2 }
        MouseArea {
            anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: m => { if (m.button === Qt.RightButton) { menu.number = row.number; menu.popup() } else Bible.clickVerse(row.number, m.modifiers) }
            onDoubleClicked: m => { if (m.button === Qt.LeftButton) Bible.doubleClick(m.modifiers) }
        }
    }
    DSMenu {
        id: menu
        property int number: 1
        DSMenuItem { text: "Show on the screen"; onTriggered: { Bible.chooseVerse(menu.number); Bible.show() } }
        DSMenuItem { text: "Take all up to this verse"; onTriggered: Bible.chooseVerse(menu.number, true) }
        DSMenuItem { text: Bible.picks.length > 0 ? "Copy the gathered places" : "Copy"; onTriggered: Bible.copyAt(menu.number) }
        DSMenuItem { visible: !Bible.gathering; height: visible ? implicitHeight : 0; text: "Select several"; onTriggered: { Bible.gather(true); Bible.chooseVerse(menu.number); Bible.pick() } }
    }
}
