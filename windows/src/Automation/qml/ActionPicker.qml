import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Render
import Amvon.Automation

/// Everything a cue, event or button can do. Type to search, arrows to move, Return to choose.
Popover {
    id: root
    signal picked(var command)
    padding: 0
    width: 580; height: 400
    onOpened: field.forceActiveFocus()
    ActionList { id: list; onPicked: c => root.picked(c); onChanged: view.currentIndex = view.count ? 0 : -1 }
    contentItem: RowLayout {
        spacing: 0
        ListView {
            id: sections
            Layout.preferredWidth: 156; Layout.fillHeight: true; Layout.leftMargin: DS.space.m
            model: list.sections; clip: true; spacing: 2; topMargin: DS.space.m; bottomMargin: DS.space.m
            boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
            ScrollBar.vertical: SlimScrollBar {}
            WheelScroll { flickable: sections }
            currentIndex: list.sections.indexOf(list.section); highlightMoveDuration: 0
            delegate: ListRow {
                required property string modelData
                width: sections.width - DS.space.m
                text: modelData; selected: list.section === modelData && list.search === ""
                onClicked: { field.text = ""; list.section = modelData; field.forceActiveFocus() }
            }
        }
        Hairline { vertical: true; Layout.fillHeight: true }
        ColumnLayout {
            spacing: 0
            RowLayout {
                Layout.margins: DS.space.m; spacing: DS.space.s
                IconButton { visible: list.isInside; symbol: "chevron.left"; label: "All presentations"; onClicked: { field.text = ""; list.search = ""; list.leave(); field.forceActiveFocus() } }
                SearchBox {
                    id: field
                    Layout.fillWidth: true
                    placeholderText: list.isInside ? "Slides of " + list.presentation : "Search every action"
                    Accessible.name: "Search"
                    onTextEdited: list.search = text
                    onAccepted: root.take(view.currentIndex)
                    Keys.onDownPressed: view.incrementCurrentIndex()
                    Keys.onUpPressed: view.decrementCurrentIndex()
                }
            }
            ListView {
                id: view
                visible: !list.isTyped
                Layout.fillWidth: true; Layout.fillHeight: true; Layout.leftMargin: DS.space.m
                model: list.rows; clip: true; spacing: 2; bottomMargin: DS.space.m
                boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
                highlightMoveDuration: 0; highlightFollowsCurrentItem: true
                ScrollBar.vertical: SlimScrollBar {}
                WheelScroll { flickable: view }
                delegate: ListRow {
                    id: line
                    required property int index
                    required property string title
                    required property string detail
                    required property string symbol
                    required property var slide
                    required property bool leadsOn
                    readonly property bool hasSlide: slide !== undefined && slide !== null
                    width: view.width - DS.space.m; height: hasSlide ? 52 : DS.height.row
                    selected: ListView.isCurrentItem
                    Accessible.name: title
                    onClicked: root.take(index)
                    Loader { active: line.hasSlide; visible: active; Layout.preferredWidth: 72; Layout.preferredHeight: 40.5; sourceComponent: SlideThumbnail { slide: line.slide; radius: 4 } }
                    Symbol { visible: !line.hasSlide; Layout.preferredWidth: 18; name: line.symbol; size: 14; color: DS.ink3 }
                    Text { Layout.fillWidth: true; text: line.title; font: DS.body; color: line.inkColor; elide: Text.ElideMiddle }
                    Text { visible: text !== ""; text: line.detail; font: DS.small; color: DS.ink3; elide: Text.ElideRight; Layout.maximumWidth: 120 }
                    Symbol { visible: line.leadsOn; name: "chevron.right"; size: 11; color: DS.ink4 }
                }
                EmptyState { anchors.fill: parent; visible: view.count === 0; symbol: "magnifyingglass"; title: "Nothing found"; hint: "Try another word." }
            }
            Loader { active: list.isTyped; visible: active; Layout.fillWidth: true; Layout.fillHeight: true; sourceComponent: TypedMidi { owner: list } }
        }
    }
    function take(row) { const inside = list.isInside; list.choose(row); if (list.isInside !== inside) { field.text = ""; field.forceActiveFocus() } }
}
