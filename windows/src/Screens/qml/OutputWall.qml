import QtQuick
import Amvon.Design
import Amvon.Render
import Amvon.Screens

/// The outputs of a screen as boxes that show what leaves them: part, corners and colours included.
Item {
    id: root
    readonly property var page: Setup.screens
    readonly property var screen: page.screen
    /// Asked again when the screen or the room changes.
    readonly property var places: screen.id ? page.frames(width, height) : []
    Repeater {
        id: boxes
        model: root.page.outputs
        Item {
            id: box
            required property var row
            required property int index
            readonly property rect place: root.places[index] || Qt.rect(0, 0, 1, 1)
            readonly property bool alone: boxes.count === 1
            readonly property bool on: row.selected && !alone
            x: place.x; y: place.y; width: place.width; height: place.height; z: row.selected ? 1 : 0
            activeFocusOnTab: !alone
            Accessible.role: Accessible.Button; Accessible.name: "Output " + (index + 1) + ", " + row.name; Accessible.selected: on
            Accessible.onPressAction: root.page.chooseOutput(index)
            Keys.onSpacePressed: root.page.chooseOutput(index)
            Keys.onReturnPressed: root.page.chooseOutput(index)
            Rectangle { anchors.fill: parent; radius: DS.radius.s; color: DS.bg }
            Loader { anchors.fill: parent; anchors.margins: 1; active: boxes.count <= 4; sourceComponent: OutputPicture { screen: root.screen.id || ""; output: box.index; part: box.row.part } }
            TapHandler { onTapped: { root.page.chooseOutput(box.index); if (!box.alone) box.forceActiveFocus() } }
            Rectangle {
                x: DS.space.s; y: parent.height - height - DS.space.s; width: Math.min(name.implicitWidth + 2 * DS.space.m, parent.width - 2 * DS.space.s); height: DS.height.chip; radius: height / 2; color: Qt.rgba(0, 0, 0, 0.6)
                Text { id: name; anchors { fill: parent; leftMargin: DS.space.m; rightMargin: DS.space.m } verticalAlignment: Text.AlignVCenter; text: box.row.label; font: DS.caption; color: DS.ink2; elide: Text.ElideRight }
            }
            Rectangle { anchors.fill: parent; radius: DS.radius.s; color: "transparent"; border.color: box.on ? DS.ink : box.activeFocus ? DS.line3 : DS.line2; border.width: box.on ? 1.5 : 1 }
            Loader { anchors.fill: parent; active: root.page.tab === "corners" && box.row.selected && !!root.page.target.cornersEnabled; sourceComponent: CornerHandles {} }
        }
    }
}
