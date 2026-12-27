import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.ShowUI

/// Search on top, then libraries and playlists, then what is in the chosen one.
Item {
    id: root
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Item {
            Layout.fillWidth: true; implicitHeight: 44
            Symbol { x: DS.space.l; anchors.verticalCenter: parent.verticalCenter; name: "magnifyingglass"; size: 15; color: DS.ink3 }
            TextBox {
                id: search
                anchors { fill: parent; leftMargin: DS.space.l + 15; rightMargin: clear.visible ? 38 : DS.space.s }
                background: null
                placeholderText: "Search songs and words"
                Accessible.name: placeholderText
                text: Show.library.query
                onTextEdited: Show.library.query = text
                onAccepted: if (Show.library.openFirstFound()) leave()
                function leave() { Show.library.query = ""; Show.wantsKeys() }
                Keys.onEscapePressed: leave()
                Keys.onDownPressed: if (results.item) results.item.takeKeys()
            }
            IconButton { id: clear; visible: Show.library.query !== ""; anchors { right: parent.right; rightMargin: DS.space.s; verticalCenter: parent.verticalCenter } size: 28; symbol: "xmark"; label: "Clear search"; onClicked: { Show.library.query = ""; search.forceActiveFocus() } }
        }
        Hairline {}
        SourceList { visible: Show.library.query === ""; Layout.fillWidth: true; Layout.preferredHeight: Math.min(Show.sourcesHeight, root.height - 200) }
        Hairline { visible: Show.library.query === ""; ResizeGap { anchors.verticalCenter: parent.verticalCenter; width: parent.width; vertical: false; value: Show.sourcesHeight; from: 90; to: 520; onDragged: v => Show.sourcesHeight = v } z: 1 }
        ContentList { visible: Show.library.query === ""; Layout.fillWidth: true; Layout.fillHeight: true }
        Loader { id: results; active: Show.library.query !== ""; visible: active; Layout.fillWidth: true; Layout.fillHeight: true; sourceComponent: SearchResults {} }
    }
    Connections {
        target: Show.library
        function onFocusSearch() { search.forceActiveFocus(); search.selectAll() }
    }
    // Questions and files to choose are asked from here: the sidebar is there from the start, whichever view is in front.
    SheetHost {}
}
