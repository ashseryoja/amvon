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
            SearchBox {
                id: search
                anchors { fill: parent; rightMargin: DS.space.s }
                leftPadding: DS.space.l + 15 + DS.space.m
                background: Item { Symbol { x: DS.space.l; anchors.verticalCenter: parent.verticalCenter; name: "magnifyingglass"; size: 15; color: DS.ink3 } }
                placeholderText: "Search songs and words"
                text: Show.library.search.query
                onTextEdited: Show.library.search.query = text
                onAccepted: if (Show.library.openFirstFound()) Show.wantsKeys()
                // It is empty then, and the slides have the keys again.
                Keys.onEscapePressed: Show.wantsKeys()
                Keys.onDownPressed: if (results.item) results.item.takeKeys()
            }
        }
        Hairline {}
        SourceList { visible: Show.library.search.query === ""; Layout.fillWidth: true; Layout.preferredHeight: Math.min(Show.options.sourcesHeight, root.height - 200) }
        Hairline { visible: Show.library.search.query === ""; ResizeGap { anchors.verticalCenter: parent.verticalCenter; width: parent.width; vertical: false; value: Show.options.sourcesHeight; from: 90; to: 520; onDragged: v => Show.options.sourcesHeight = v } z: 1 }
        ContentList { visible: Show.library.search.query === ""; Layout.fillWidth: true; Layout.fillHeight: true }
        Loader { id: results; active: Show.library.search.query !== ""; visible: active; Layout.fillWidth: true; Layout.fillHeight: true; sourceComponent: SearchResults {} }
    }
    Connections {
        target: Show.library
        function onFocusSearch() { search.forceActiveFocus(); search.selectAll() }
    }
    // Questions and files to choose are asked from here: the sidebar is there from the start, whichever view is in front.
    SheetHost {}
}
