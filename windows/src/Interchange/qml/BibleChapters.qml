import QtQuick
import Amvon.Design
import Amvon.Interchange

BibleRows {
    id: root
    model: Bible.chapters
    Accessible.role: Accessible.List; Accessible.name: "Chapters"
    Connections { target: Bible; function onRevealChapter(row) { root.reveal(row) } }
    delegate: ListRow {
        id: row
        required property int number
        required property bool chosen
        required property bool live
        required property bool there
        width: root.rowWidth; selected: chosen; enabled: there
        Accessible.name: "Chapter " + number; Accessible.selected: chosen
        onClicked: Bible.chooseChapter(number)
        contentItem: Item {
            Text { anchors { left: parent.left; leftMargin: DS.space.m + DS.space.s; verticalCenter: parent.verticalCenter } text: row.number; font: Qt.font({ family: DS.body.family, pixelSize: DS.body.pixelSize, features: { "tnum": 1 } }); color: row.inkColor; opacity: row.there ? 1 : 0.35 }
            AirDot { visible: row.live; anchors { right: parent.right; rightMargin: DS.space.m; verticalCenter: parent.verticalCenter } }
        }
    }
}
