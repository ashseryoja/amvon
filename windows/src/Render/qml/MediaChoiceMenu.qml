import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design
import Amvon.Render

/// Size on the screen and what happens at the end, lying open in a context menu: they are what is changed most, often a moment before the media is needed.
/// The same for items of the bins, for playlists and for media on a slide.
/// `DSMenu { id: menu; MediaChoiceMenu { menu: menu; item: page.media; onPicked: c => page.choose(c) } … }`, and `MediaChoices::apply(c, item)` for each item on the other side.
Instantiator {
    id: root
    required property Menu menu
    /// The place of the first of them among the items of the menu.
    property int at: 0
    property alias item: list.item
    property alias inList: list.inList
    /// "size:fill", "end:loop" …
    signal picked(string choice)
    readonly property MediaChoices choices: MediaChoices { id: list }
    model: list.rows
    onObjectAdded: (index, object) => menu.insertItem(at + index, object)
    onObjectRemoved: (index, object) => { for (let i = menu.count - 1; i >= 0; --i) if (menu.itemAt(i) === object) menu.takeItem(i) }
    delegate: DSMenuItem {
        id: row
        required property var modelData
        text: modelData.isHeader ? "" : modelData.title
        checkable: !modelData.isHeader; checked: modelData.checked
        enabled: !modelData.isHeader; opacity: 1
        implicitHeight: modelData.isHeader ? 24 : 28
        Accessible.name: modelData.title
        onTriggered: { checked = Qt.binding(() => modelData.checked); if (modelData.choice) root.picked(modelData.choice) }
        Text { visible: row.modelData.isHeader; x: 10; anchors.verticalCenter: parent.verticalCenter; text: row.modelData.title; font: DS.caption; color: DS.ink3 }
    }
}
