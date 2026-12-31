import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Screens

/// Layers down, screens across, from the front of the picture to its back. A white dot means the screen shows the layer.
Flickable {
    id: root
    readonly property var page: Setup.looks
    readonly property var screens: page.columns
    readonly property int count: screens.count
    /// With many screens the columns get narrower before the table starts to scroll.
    readonly property real column: Math.floor(Math.min(176, Math.max(120, (width - 2 * DS.space.xl - 150) / Math.max(count, 1) - DS.space.l)))
    readonly property var lines: [
        { name: "Mask", symbol: "circle.dashed", height: 40, menu: "lookMask", field: "mask" },
        { name: "Timers", symbol: "timer", height: 32, field: "timers" }, { name: "Props", symbol: "seal", height: 32, field: "props" }, { name: "Announcements", symbol: "megaphone", height: 32, field: "announcements" },
        { name: "Presentation", symbol: "rectangle.on.rectangle", height: 40, menu: "lookTheme", field: "theme", tip: "The style of the words. Every song can take that of one theme slide; its file does not change." },
        { name: "Slide", symbol: "text.alignleft", height: 28, field: "slide", part: true }, { name: "Media", symbol: "photo", height: 28, field: "media", part: true },
        { name: "Video input", symbol: "video", height: 32, field: "videoInput" }]
    contentWidth: table.width + 2 * DS.space.xl; contentHeight: table.height
    implicitHeight: table.height
    clip: true; boundsBehavior: Flickable.StopAtBounds
    interactive: contentWidth > width
    ScrollBar.horizontal: SlimScrollBar {}
    Column {
        id: table
        x: DS.space.xl; width: 150 + root.count * (root.column + DS.space.l)
        Row {
            leftPadding: 150 + DS.space.l; bottomPadding: DS.space.m; spacing: DS.space.l
            readonly property real tallest: { let h = 0; for (let i = 0; i < pictures.count; ++i) { const p = pictures.itemAt(i); if (p) h = Math.max(h, p.picture) } return h }
            Repeater {
                id: pictures
                model: root.screens
                Column {
                    id: head
                    required property var row
                    readonly property real picture: Math.round(root.column / head.row.aspect)
                    topPadding: parent.tallest - picture
                    spacing: DS.space.s
                    Rectangle {
                        width: root.column; height: head.picture; radius: DS.radius.s; color: DS.bg
                        LookPreview { anchors { fill: parent; margins: 1 } screenID: head.row.id; look: root.page.shown }
                        Rectangle { anchors.fill: parent; radius: DS.radius.s; color: "transparent"; border.color: DS.line2 }
                    }
                    Text { width: root.column; text: head.row.name; font: DS.strong; color: DS.ink; elide: Text.ElideRight }
                }
            }
        }
        Repeater {
            model: root.lines
            Column {
                id: line
                required property var modelData
                readonly property bool isPart: !!modelData.part
                width: table.width
                Hairline { visible: !line.isPart; width: parent.width }
                Row {
                    height: line.modelData.height; spacing: DS.space.l
                    Item {
                        width: 150; height: parent.height
                        Symbol { id: sign; x: line.isPart ? DS.space.xxl : 0; anchors.verticalCenter: parent.verticalCenter; name: line.modelData.symbol; size: line.isPart ? 15 : 17; color: line.isPart ? DS.ink3 : DS.ink2 }
                        Text { anchors { left: sign.left; leftMargin: 18 + DS.space.m; right: parent.right; verticalCenter: parent.verticalCenter } text: line.modelData.name; font: line.isPart ? DS.small : DS.body; color: line.isPart ? DS.ink3 : DS.ink2; elide: Text.ElideRight }
                        HoverHandler { id: over }
                        Tip { text: line.modelData.tip || ""; shown: over.hovered }
                    }
                    Repeater {
                        model: root.screens
                        Item {
                            id: cell
                            required property var row
                            width: root.column; height: parent.height
                            Loader {
                                anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter }
                                sourceComponent: line.modelData.menu ? menu : dot
                            }
                            Component { id: menu; SetupChoice { label: (line.modelData.name === "Mask" ? "Mask" : "Text style") + " on " + cell.row.name; name: line.modelData.menu; argument: cell.row.id; text: cell.row[line.modelData.field] } }
                            Component {
                                id: dot
                                AbstractButton {
                                    id: button
                                    readonly property bool on: cell.row[line.modelData.field]
                                    implicitHeight: line.modelData.height
                                    focusPolicy: Qt.TabFocus
                                    Accessible.role: Accessible.CheckBox; Accessible.name: line.modelData.name + " on " + cell.row.name; Accessible.checked: on
                                    onClicked: root.page.toggle(cell.row.id, line.modelData.field)
                                    background: Item {
                                        Rectangle {
                                            anchors.verticalCenter: parent.verticalCenter; width: 20; height: 20; radius: 10
                                            color: button.on ? DS.ink : button.hovered ? DS.hover : "transparent"; border.color: DS.line3; border.width: button.on ? 0 : 1
                                            Symbol { visible: button.on; anchors.centerIn: parent; name: "checkmark"; size: 13; color: DS.bg }
                                        }
                                        Rectangle { visible: button.visualFocus; x: -3; anchors.verticalCenter: parent.verticalCenter; width: 26; height: 26; radius: 13; color: "transparent"; border.color: DS.line3 }
                                    }
                                    Tip { x: 0; text: (button.on ? "Hide " : "Show ") + line.modelData.name.toLowerCase() + " on " + cell.row.name; shown: button.hovered }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
