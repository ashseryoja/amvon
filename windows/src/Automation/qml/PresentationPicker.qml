import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Automation

/// All presentations, to open the timeline of one.
Popover {
    id: root
    required property TimelinePage owner
    property var hits: []
    padding: 0
    width: 360; height: 380
    function openAt(item) { anchor = item; field.text = ""; hits = owner.presentations(""); open(); field.forceActiveFocus() }
    function take(i) { if (i < 0 || i >= hits.length) return; const p = hits[i].path; close(); owner.open(p) }
    contentItem: ColumnLayout {
        spacing: 0
        TextBox {
            id: field
            Layout.fillWidth: true; Layout.margins: DS.space.m
            placeholderText: "Search"; Accessible.name: "Search"
            onTextEdited: { root.hits = root.owner.presentations(text); view.currentIndex = root.hits.length ? 0 : -1 }
            onAccepted: root.take(Math.max(0, view.currentIndex))
            Keys.onDownPressed: view.incrementCurrentIndex()
            Keys.onUpPressed: view.decrementCurrentIndex()
        }
        ListView {
            id: view
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.leftMargin: DS.space.m
            model: root.hits; clip: true; spacing: 2; bottomMargin: DS.space.m; reuseItems: true
            boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton; highlightMoveDuration: 0
            currentIndex: -1
            ScrollBar.vertical: SlimScrollBar {}
            WheelScroll { flickable: view }
            delegate: ListRow {
                id: line
                required property var modelData
                required property int index
                width: view.width - DS.space.m
                selected: view.currentIndex >= 0 ? ListView.isCurrentItem : modelData.isOpen
                Accessible.name: modelData.title
                onClicked: root.take(index)
                Text { Layout.fillWidth: true; text: line.modelData.title; font: DS.body; color: line.inkColor; elide: Text.ElideRight }
                Symbol { visible: line.modelData.hasTimeline; name: "timeline.selection"; size: 14; color: DS.ink2; Accessible.role: Accessible.StaticText; Accessible.name: "Has a timeline"; HoverHandler { id: over } Tip { text: "Has a timeline"; shown: over.hovered } }
                Text { text: line.modelData.library; font: DS.small; color: DS.ink3; elide: Text.ElideRight; Layout.maximumWidth: 120 }
            }
            EmptyState { anchors.fill: parent; visible: view.count === 0; symbol: "magnifyingglass"; title: "Nothing found"; hint: "Try another word." }
        }
    }
}
