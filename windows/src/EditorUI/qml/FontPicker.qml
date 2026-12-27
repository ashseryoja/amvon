import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design

/// The family of the letters, with a list in which every font shows itself.
FieldFace {
    id: root
    property var sheet
    readonly property string family: sheet.now.family || ""
    label: "Font"
    text: family || "Several fonts"
    isWarning: sheet.now.fontMissing === true
    tip: isWarning ? "“" + family + "” is not installed here. The slide shows a similar font and keeps the name." : "Font"
    isOpen: pop.visible
    onClicked: { words.text = ""; list.model = FontList.find(""); pop.open(); words.forceActiveFocus(); const i = list.model.findIndex(f => f.section !== "Recent" && f.name === family); if (i >= 0) list.positionViewAtIndex(i, ListView.Center) }
    SidePopover {
        id: pop
        anchor: root
        contentItem: ColumnLayout {
            spacing: 0
            TextBox { id: words; Layout.fillWidth: true; Layout.margins: DS.space.m; placeholderText: "Search fonts"; symbol: "magnifyingglass"; onTextEdited: list.model = FontList.find(text); onAccepted: if (list.count) root.sheet.set("family", list.model[0].name) }
            ListView {
                id: list
                implicitWidth: 254; Layout.fillWidth: true; Layout.leftMargin: DS.space.m; Layout.rightMargin: DS.space.m; Layout.preferredHeight: 334
                clip: true; reuseItems: true; boundsBehavior: Flickable.StopAtBounds
                bottomMargin: DS.space.s
                ScrollBar.vertical: SlimScrollBar {}
                WheelScroll { flickable: list }
                section.property: "modelData.section"
                section.delegate: SectionLabel { required property string section; visible: section !== ""; leftPadding: DS.space.m; height: section ? 24 : 0; verticalAlignment: Text.AlignVCenter; text: section }
                delegate: ListRow {
                    id: row
                    required property var modelData
                    width: ListView.view.width
                    selected: modelData.name === root.family
                    text: modelData.name
                    font: Qt.font({ family: modelData.name, pixelSize: 14 })
                    Accessible.name: modelData.name
                    onClicked: root.sheet.set("family", modelData.name)
                }
            }
        }
    }
}
