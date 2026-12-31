import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Interchange

/// Verses found by their words.
ColumnLayout {
    id: root
    spacing: 0
    RowLayout {
        Layout.fillWidth: true; Layout.preferredHeight: 44; Layout.leftMargin: DS.space.l; Layout.rightMargin: DS.space.l
        spacing: DS.space.m
        Text { Layout.fillWidth: true; text: Bible.total === 0 ? (Bible.looking ? "" : "Nothing found") : Bible.total > list.count ? "First " + list.count + " of " + Interchange.counted(Bible.total) + " verses" : Interchange.counted(Bible.total) + (Bible.total === 1 ? " verse" : " verses"); font: DS.small; color: DS.ink3; elide: Text.ElideRight }
        Segments { items: [{ value: false, title: "Whole Bible" }, { value: true, title: Bible.bookName || "This book" }]; value: Bible.searchesBook; onPicked: v => Bible.searchesBook = v }
    }
    Hairline {}
    BibleRows {
        id: list
        Layout.fillWidth: true; Layout.fillHeight: true
        inset: DS.space.m
        model: Bible.hits
        Accessible.role: Accessible.List; Accessible.name: "Found verses"
        Connections { target: Bible; function onRevealHit(row) { if (row === 0) list.toTop(); else list.reveal(row) } }
        delegate: Item {
            id: row
            required property int index
            required property string title
            required property string words
            required property bool chosen
            required property bool live
            required property bool picked
            width: list.rowWidth; height: 18 + 4 + text.implicitHeight - 2 + 2 * DS.space.m + 2
            Accessible.role: Accessible.ListItem; Accessible.name: title; Accessible.selected: chosen
            Accessible.onPressAction: { Bible.clickHit(index, Bible.gathering ? Qt.ControlModifier : 0); if (!Bible.gathering) Bible.show() }
            Rectangle { anchors { fill: parent; topMargin: 1; bottomMargin: 1 } radius: DS.radius.s; color: DS.selected; visible: row.chosen }
            Row {
                x: DS.space.m; y: 1 + DS.space.m; height: 18; spacing: DS.space.s
                Tick { visible: Bible.gathering; anchors.verticalCenter: parent.verticalCenter; on: row.picked }
                Text { anchors.verticalCenter: parent.verticalCenter; text: row.title; font: DS.small; color: DS.ink }
                AirDot { visible: row.live; anchors.verticalCenter: parent.verticalCenter }
            }
            Text { id: text; x: DS.space.m; y: 1 + DS.space.m + 22; width: parent.width - 2 * x; text: row.words.replace(/\x01/g, "<font color=\"#ffffff\">").replace(/\x02/g, "</font>"); textFormat: Text.StyledText; font: DS.text(14); lineHeight: 20; lineHeightMode: Text.FixedHeight; wrapMode: Text.Wrap; color: DS.ink3 }
            MouseArea { anchors.fill: parent; onClicked: m => Bible.clickHit(row.index, m.modifiers); onDoubleClicked: m => Bible.doubleClick(m.modifiers) }
        }
    }
}
