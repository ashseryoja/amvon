import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

/// A choice from a long list, found by typing a part of its name: fonts, presentations, slides.
/// `find(words)` gives `[{value, title, detail, section, font}]`, all but the title as needed; it is asked only while the list is open.
/// `PickList { label: "Presentation"; text: page.name; value: page.id; find: words => page.songs(words); onPicked: v => page.id = v }`
MenuButton {
    id: root
    property var value
    property string prompt: "Search"
    property string nothing: "Nothing found"
    property var find: words => []
    /// The list opens beside its button, towards the middle of the window, so that a narrow panel stays in sight.
    property bool beside: false
    signal picked(var value)
    isOpen: list.item ? list.item.visible : false
    onOpening: { list.active = true; list.item.start() }
    Loader {
        id: list
        active: false
        sourceComponent: Popover {
            id: pop
            property var hits: []
            function start() { field.text = ""; search(); open(); field.forceActiveFocus(); const i = hits.findIndex(h => h.value === root.value && h.section !== "Recent"); view.currentIndex = i; if (i >= 0) view.positionViewAtIndex(i, ListView.Center) }
            function search() { hits = root.find(field.text.trim()); view.currentIndex = field.text !== "" && hits.length ? 0 : -1; view.positionViewAtBeginning() }
            function pick(i) { if (i < 0 || i >= hits.length) return; const v = hits[i].value === undefined ? hits[i].title : hits[i].value; close(); root.picked(v) }
            anchor: root
            x: root.beside ? -width - DS.space.m : Math.round((root.width - width) / 2)
            y: root.beside ? Math.round((root.height - height) / 2) : root.height + 8
            padding: DS.space.m
            contentItem: ColumnLayout {
                spacing: DS.space.s
                SearchBox {
                    id: field
                    Layout.preferredWidth: Math.max(254, Math.min(316, root.width))
                    placeholderText: root.prompt
                    onTextEdited: pop.search()
                    onAccepted: pop.pick(view.currentIndex)
                    Keys.onDownPressed: view.incrementCurrentIndex()
                    Keys.onUpPressed: view.decrementCurrentIndex()
                }
                ListView {
                    id: view
                    Layout.fillWidth: true; Layout.preferredHeight: 300
                    model: pop.hits; clip: true; spacing: 2; reuseItems: true
                    boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
                    highlightMoveDuration: 0
                    ScrollBar.vertical: SlimScrollBar {}
                    WheelScroll { flickable: view }
                    section.property: pop.hits.length && pop.hits[0].section !== undefined ? "modelData.section" : ""
                    section.delegate: SectionLabel { required property string section; visible: section !== ""; leftPadding: DS.space.m; height: section ? 26 : 0; verticalAlignment: Text.AlignVCenter; text: section }
                    delegate: ListRow {
                        id: line
                        required property var modelData
                        required property int index
                        readonly property bool isNow: (modelData.value === undefined ? modelData.title : modelData.value) === root.value
                        width: view.width
                        selected: ListView.isCurrentItem
                        Accessible.role: Accessible.ListItem; Accessible.name: modelData.title
                        onClicked: pop.pick(index)
                        Text { Layout.fillWidth: true; text: line.modelData.title; font: line.modelData.font ? Qt.font({ family: line.modelData.font, pixelSize: 14 }) : DS.body; color: line.inkColor; elide: Text.ElideRight }
                        Text { visible: text !== ""; text: line.modelData.detail || ""; font: DS.caption; color: DS.ink3 }
                        Symbol { visible: line.isNow; name: "checkmark"; size: 13; color: DS.ink2 }
                    }
                    Text { anchors.centerIn: parent; visible: view.count === 0; text: root.nothing; font: DS.small; color: DS.ink3 }
                }
            }
        }
    }
}
