import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Render
import Amvon.LiveTools

/// Picks a slide of the open presentation to copy.
Modal {
    id: root
    property var slides: []
    property string picked
    property string from
    function start() { slides = Tools.openSlides(); from = Tools.openName(); picked = Tools.chosenSlide(); background.checked = false; open() }
    function make() { if (picked === "") return; close(); Tools.newFromSlide(picked, background.checked) }
    width: 640; height: 480
    ColumnLayout {
        anchors.fill: parent; spacing: 0
        PanelHeader { title: "Copy a slide"; detail: root.from; Layout.leftMargin: DS.space.s; Layout.topMargin: DS.space.s }
        GridView {
            id: grid
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.leftMargin: DS.space.l; Layout.rightMargin: DS.space.l
            clip: true; model: root.slides; boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
            readonly property int columns: Math.max(1, Math.floor((width + DS.space.m) / (150 + DS.space.m)))
            cellWidth: Math.floor(width / columns); cellHeight: Math.round((cellWidth - DS.space.m) * 9 / 16) + 24 + DS.space.m
            ScrollBar.vertical: SlimScrollBar {}
            WheelScroll { flickable: grid }
            delegate: Item {
                id: cell
                required property var modelData
                width: grid.cellWidth; height: grid.cellHeight
                Card {
                    anchors { fill: parent; rightMargin: DS.space.m; bottomMargin: DS.space.m }
                    selected: cell.modelData.cue === root.picked; live: cell.modelData.isLive && !selected
                    SlidePicture { width: parent.width; height: Math.round(width * 9 / 16); slide: cell.modelData.slide }
                    Text { anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: DS.space.m; rightMargin: DS.space.m } height: 24; verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignHCenter; text: cell.modelData.title; font: DS.caption; color: DS.ink2; elide: Text.ElideRight }
                    AbstractButton { anchors.fill: parent; focusPolicy: Qt.TabFocus; Accessible.name: cell.modelData.title; onClicked: root.picked = cell.modelData.cue; onDoubleClicked: { root.picked = cell.modelData.cue; root.make() } }
                }
            }
        }
        Hairline { Layout.fillWidth: true }
        RowLayout {
            Layout.margins: DS.space.l; spacing: DS.space.m
            Toggle { id: background; text: "With its background" }
            Item { Layout.fillWidth: true }
            DSButton { text: "Cancel"; onClicked: root.close() }
            DSButton { text: "Make prop"; kind: "primary"; enabled: root.picked !== ""; onClicked: root.make() }
        }
    }
}
