import QtQuick
import Amvon.Design
import Amvon.Interchange

BibleRows {
    id: root
    model: Bible.books
    Accessible.role: Accessible.List; Accessible.name: "Books"
    Component.onCompleted: Qt.callLater(() => Bible.reveal())
    Connections { target: Bible; function onRevealBook(row) { root.reveal(row) } }
    Text { parent: root; visible: root.count === 0; x: DS.space.s + DS.space.m; y: x; width: root.width - 2 * x; wrapMode: Text.Wrap; text: Bible.hasText ? "↩ looks for these words in the text" : "Reading the text"; font: DS.small; color: DS.ink3 }
    delegate: ListRow {
        id: row
        required property string key
        required property string name
        required property string said
        required property bool chosen
        required property bool live
        width: root.rowWidth; selected: chosen
        Accessible.name: name; Accessible.selected: chosen
        onClicked: Bible.clickBook(key)
        contentItem: Item {
            Text { id: words; anchors { left: parent.left; leftMargin: DS.space.m; verticalCenter: parent.verticalCenter } width: Math.min(implicitWidth, parent.width - 2 * DS.space.m - (row.live ? 7 + DS.space.s : 0)); text: row.name; font: DS.body; color: row.inkColor; elide: Text.ElideRight }
            Text { visible: row.said !== ""; anchors { left: words.right; leftMargin: DS.space.s; right: parent.right; rightMargin: DS.space.m + (row.live ? 7 + DS.space.s : 0); verticalCenter: parent.verticalCenter } horizontalAlignment: Text.AlignRight; text: row.said; font: DS.caption; color: DS.ink4; elide: Text.ElideRight }
            AirDot { visible: row.live; anchors { right: parent.right; rightMargin: DS.space.m; verticalCenter: parent.verticalCenter } }
        }
    }
}
