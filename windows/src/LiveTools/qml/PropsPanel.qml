import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.Render
import Amvon.LiveTools

Item {
    id: root
    ColumnLayout {
        anchors.fill: parent; spacing: 0
        PanelHeader {
            title: "Props"
            IconButton { visible: Tools.propsShown; symbol: "xmark.circle"; label: "Hide all props"; onClicked: Tools.hideProps() }
            IconButton {
                id: more
                symbol: "ellipsis"; label: "Prop options"; onClicked: options.popup(more, 0, more.height + 4)
                DSMenu {
                    id: options
                    DSMenuItem { text: "One prop at a time"; checkable: true; checked: Tools.onePropAtATime; onTriggered: Tools.onePropAtATime = !Tools.onePropAtATime }
                    DSMenuSeparator {}
                    DSMenuItem { text: "Edit props…"; symbol: "pencil"; onTriggered: Tools.edit("props") }
                }
            }
            IconButton { id: plus; symbol: "plus"; label: "Add prop"; onClicked: adding.popup(plus, 0, plus.height + 4); NewPropMenu { id: adding; questions: asking } }
        }
        EmptyState {
            visible: Tools.propCount === 0; Layout.fillWidth: true; Layout.fillHeight: true
            symbol: "seal"; title: "No props yet"; hint: "A logo, a lower third or a countdown that stays while slides change."
            DSButton { text: "Add text"; kind: "primary"; onClicked: Tools.newText() }
            DSButton { text: "Add picture…"; kind: "outline"; onClicked: adding.picture() }
        }
        CollectionFilter { visible: Tools.propCount > 0 && names.length > 1; Layout.fillWidth: true; Layout.leftMargin: DS.space.m; Layout.rightMargin: DS.space.m; names: Tools.propCollections; value: Tools.propCollection; onPicked: v => Tools.propCollection = v }
        GridView {
            id: grid
            visible: Tools.propCount > 0; Layout.fillWidth: true; Layout.fillHeight: true; Layout.leftMargin: DS.space.m
            model: Tools.props; clip: true; topMargin: DS.space.m
            boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
            readonly property int columns: Math.max(1, Math.floor(width / (130 + DS.space.m)))
            cellWidth: Math.floor(width / columns); cellHeight: Math.round((cellWidth - DS.space.m) * 9 / 16) + 26 + DS.space.m
            ScrollBar.vertical: SlimScrollBar {}
            WheelScroll { flickable: grid }
            delegate: Item {
                id: tile
                required property string key
                required property string name
                required property var slide
                required property bool live
                width: grid.cellWidth; height: grid.cellHeight
                AbstractButton {
                    id: button
                    anchors { fill: parent; rightMargin: DS.space.m; bottomMargin: DS.space.m }
                    opacity: order.dragging ? 0.5 : 1
                    focusPolicy: Qt.TabFocus
                    Accessible.name: tile.name; Accessible.description: tile.live ? "Shown" : "Hidden"
                    onClicked: Tools.showProp(tile.key, !tile.live)
                    contentItem: Card {
                        live: tile.live
                        SlidePicture { width: parent.width; height: Math.round(width * 9 / 16); slide: tile.slide }
                        Text { anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: DS.space.m; rightMargin: DS.space.m } height: 26; verticalAlignment: Text.AlignVCenter; text: tile.name; font: DS.small; color: tile.live || button.hovered ? DS.ink : DS.ink2; elide: Text.ElideRight }
                    }
                    background: Rectangle { radius: DS.radius.m; color: button.hovered ? DS.hover : "transparent"; border.color: DS.line3; border.width: button.visualFocus ? 2 : 0 }
                    Tip { text: (tile.live ? "Hide " : "Show ") + tile.name; shown: button.hovered && !button.down }
                    TapHandler { acceptedButtons: Qt.RightButton; onTapped: { menu.key = tile.key; menu.popup() } }
                    Reorder { id: order; kind: "prop"; upright: true; key: tile.key; rows: Tools.props; onDropped: (k, before) => Tools.move("props", k, before) }
                }
            }
            footer: Item { width: grid.width; height: 24; Reorder { kind: "prop"; movable: false; onDropped: k => Tools.move("props", k, "") } }
        }
    }
    DSMenu {
        id: menu
        property string key
        DSMenuItem { text: "Edit…"; symbol: "pencil"; onTriggered: Tools.edit("props", menu.key) }
        DSMenuItem { text: "Open in slide editor"; symbol: "square.and.pencil"; enabled: Tools.hasSlideEditor; onTriggered: Tools.openPropInEditor(menu.key) }
        DSMenuItem { text: "Duplicate"; symbol: "plus.square.on.square"; onTriggered: Tools.duplicate("props", menu.key) }
        DSMenuSeparator {}
        DSMenuItem { text: "Delete…"; symbol: "trash"; danger: true; onTriggered: asking.remove("props", menu.key) }
    }
    Questions { id: asking }
}
