import QtQuick
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.Render
import Amvon.Interchange

/// What people see, and what they saw before.
Item {
    id: root
    readonly property var screen: Interchange.screen
    Blank { anchors.fill: parent }
    ColumnLayout {
        anchors.fill: parent; spacing: 0
        ColumnLayout {
            Layout.fillWidth: true; Layout.margins: DS.space.l
            spacing: DS.space.m
            Item {
                visible: !!root.screen.id; Layout.fillWidth: true; Layout.preferredHeight: width / (root.screen.aspect || 16 / 9)
                OutputView { anchors.fill: parent; screenID: root.screen.id || ""; Accessible.role: Accessible.Graphic; Accessible.name: "Preview of " + (root.screen.name || "") }
                Corners { anchors.fill: parent }
            }
            RowLayout {
                Layout.fillWidth: true; spacing: DS.space.s
                Rectangle { implicitWidth: 7; implicitHeight: 7; radius: 3.5; color: Bible.showsSlide && App.live.audienceEnabled ? DS.live : DS.ink4 }
                Text { Layout.fillWidth: true; Layout.maximumWidth: Math.ceil(implicitWidth); text: Bible.airTitle || (Bible.showsSlide ? "Another slide" : "Nothing on the screen"); font: DS.body; color: Bible.showsSlide ? DS.ink : DS.ink3; elide: Text.ElideRight }
                Text { visible: Bible.airPart !== ""; text: Bible.airPart; font: DS.small; color: DS.ink3 }
                Item { Layout.fillWidth: true }
                DSButton { text: "Clear"; kind: "outline"; enabled: Bible.showsSlide; tip: "Take the words off the screen"; onClicked: Bible.clear() }
            }
            DSButton { Layout.fillWidth: true; text: "Change the look…"; symbol: "textformat"; kind: "outline"; tip: "Font, size, colour and place of the verse and of the reference"; onClicked: Bible.editsLook = true }
            RowLayout {
                visible: !App.live.audienceEnabled; spacing: DS.space.s
                Text { text: "People do not see it yet."; font: DS.small; color: DS.ink3 }
                Text {
                    text: "Turn on Audience"; font.family: DS.small.family; font.pixelSize: DS.small.pixelSize; font.underline: true; color: DS.ink
                    Accessible.role: Accessible.Button; Accessible.name: text; Accessible.onPressAction: App.live.audienceEnabled = true
                    TapHandler { onTapped: App.live.audienceEnabled = true }
                    HoverHandler { id: over; cursorShape: Qt.PointingHandCursor }
                    Tip { text: "Turn the outputs for the audience on"; shown: over.hovered }
                }
            }
        }
        Hairline {}
        PanelHeader { title: "History"; IconButton { visible: Bible.history.count > 0; symbol: "trash"; label: "Clear the history"; onClicked: Bible.forgetHistory() } }
        Item {
            Layout.fillWidth: true; Layout.fillHeight: true
            EmptyState { anchors.fill: parent; visible: Bible.history.count === 0; symbol: "clock"; title: "Nothing shown yet"; hint: "Type a book, Tab, chapter, Tab, verse, ↩ to the screen." }
            BibleRows {
                id: list
                anchors.fill: parent; topMargin: 0; visible: Bible.history.count > 0
                model: Bible.history
                Accessible.role: Accessible.List; Accessible.name: "History"
                delegate: ListRow {
                    id: row
                    required property string title
                    required property bool chosen
                    width: list.rowWidth; text: title; selected: chosen
                    Accessible.name: title
                    MouseArea { parent: row; anchors.fill: parent; hoverEnabled: true; onClicked: m => Bible.clickHistory(row.title, m.modifiers); onDoubleClicked: m => Bible.doubleClick(m.modifiers); Tip { text: "Click to choose, double-click to show"; shown: parent.containsMouse } }
                }
            }
        }
    }
}
