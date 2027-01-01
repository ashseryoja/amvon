import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.ShowUI

/// The order as a row of chips. Groups can repeat; slides are never copied.
Item {
    id: root
    implicitHeight: column.implicitHeight + 2 * DS.space.l
    property int dragging: -1
    property int target: -1
    ColumnLayout {
        id: column
        anchors { left: parent.left; right: parent.right; top: parent.top; leftMargin: DS.space.xl; rightMargin: DS.space.xl; topMargin: DS.space.l }
        spacing: DS.space.l
        RowLayout {
            spacing: DS.space.m
            Text { Layout.fillWidth: true; text: Show.arrangements.name; font: DS.title; color: DS.ink; elide: Text.ElideRight }
            ShowChoice { look: "icon"; visible: Show.arrangements.isArranged; symbol: "ellipsis"; label: "Arrangement actions"; name: "arrangementActions" }
            DSButton { text: "New"; kind: "outline"; onClicked: Show.arrangements.ask() }
            IconButton { symbol: "xmark"; label: "Close arrangement editor"; onClicked: Show.arrangements.isOpen = false }
        }
        Text { visible: !Show.arrangements.isArranged; Layout.fillWidth: true; text: "Repeat, skip or reorder groups without copying slides."; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap }
        Flow {
            id: flow
            visible: Show.arrangements.isArranged
            Layout.fillWidth: true
            spacing: DS.space.s
            /// The gap between chips that is closest to a point.
            function gapAt(x, y) {
                let best = 0, least = Infinity
                for (let i = 0; i < chips.count; ++i) {
                    const c = chips.itemAt(i)
                    if (!c) continue
                    const dy = Math.max(0, c.y - y, y - c.y - c.height) * 4
                    for (const s of [0, 1]) { const d = Math.abs(x - c.x - s * c.width) + dy; if (d < least) { least = d; best = i + s } }
                }
                return best
            }
            Repeater {
                id: chips
                model: Show.arrangements.order
                Rectangle {
                    id: chip
                    required property int index
                    required property var modelData
                    width: Math.min(flow.width, 200, words.implicitWidth + 53); height: 28; radius: 14; color: DS.raised
                    opacity: root.dragging === index ? 0.4 : 1
                    border.color: DS.live; border.width: modelData.playing ? 1.5 : 0
                    Accessible.role: Accessible.ListItem; Accessible.name: modelData.name
                    Rectangle { x: DS.space.l; anchors.verticalCenter: parent.verticalCenter; width: 7; height: 7; radius: 3.5; color: chip.modelData.color }
                    Text { id: words; x: DS.space.l + 7 + DS.space.s; width: chip.width - x - 28; anchors.verticalCenter: parent.verticalCenter; text: chip.modelData.name; font: DS.small; color: chip.modelData.missing ? DS.ink4 : DS.ink; elide: Text.ElideRight }
                    Rectangle { visible: root.target === chip.index || (root.target === chips.count && chip.index === chips.count - 1); x: root.target === chip.index ? -4 : chip.width + 2; width: 2; height: parent.height; radius: 1; color: DS.ink }
                    HoverHandler { id: over }
                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        preventStealing: true
                        property point start
                        onPressed: m => start = Qt.point(m.x, m.y)
                        onPositionChanged: m => {
                            if (!(pressedButtons & Qt.LeftButton) || (root.dragging < 0 && Math.abs(m.x - start.x) + Math.abs(m.y - start.y) < Application.styleHints.startDragDistance)) return
                            root.dragging = chip.index
                            const p = mapToItem(flow, m.x, m.y)
                            root.target = p.y < -30 || p.y > flow.height + 30 ? -1 : flow.gapAt(p.x, p.y)
                        }
                        onReleased: { const from = root.dragging, to = root.target; root.dragging = -1; root.target = -1; if (from >= 0 && to >= 0 && to !== from && to !== from + 1) Show.arrangements.moveChip(from, to) }
                        onCanceled: { root.dragging = -1; root.target = -1 }
                        onClicked: m => { if (m.button === Qt.RightButton) menu.of("chip", chip.index) }
                    }
                    AbstractButton {
                        anchors.right: parent.right; width: 28; height: 28; focusPolicy: Qt.TabFocus
                        opacity: over.hovered || visualFocus ? 1 : 0.35
                        Accessible.name: "Remove " + chip.modelData.name
                        contentItem: Item { Symbol { anchors.centerIn: parent; name: "xmark"; size: 10; color: DS.ink3 } }
                        background: Rectangle { radius: 14; color: "transparent"; border.color: DS.line3; border.width: parent.visualFocus ? 1 : 0 }
                        Tip { text: "Remove"; shown: parent.hovered }
                        onClicked: Show.arrangements.removeChip(chip.index)
                    }
                }
            }
        }
        SectionLabel { visible: Show.arrangements.isArranged; text: "Add a group" }
        Flow {
            visible: Show.arrangements.isArranged
            Layout.fillWidth: true
            spacing: DS.space.s
            Repeater {
                model: Show.arrangements.groups
                AbstractButton {
                    id: add
                    required property int index
                    required property var modelData
                    width: Math.min(200, name.implicitWidth + 53); height: 28; focusPolicy: Qt.TabFocus
                    Accessible.name: "Add “" + modelData.name + "” at the end"
                    onClicked: Show.arrangements.addChip(index)
                    contentItem: Item {
                        Symbol { x: DS.space.l; anchors.verticalCenter: parent.verticalCenter; name: "plus"; size: 10; color: DS.ink3 }
                        Rectangle { x: 28; anchors.verticalCenter: parent.verticalCenter; width: 7; height: 7; radius: 3.5; color: add.modelData.color }
                        Text { id: name; x: 41; width: add.width - x - DS.space.l; anchors.verticalCenter: parent.verticalCenter; text: add.modelData.name; font: DS.small; color: DS.ink2; elide: Text.ElideRight }
                    }
                    background: Rectangle { radius: 14; color: add.hovered ? DS.raised : "transparent"; border.color: add.visualFocus ? DS.line3 : DS.line }
                    Tip { text: "Add “" + add.modelData.name + "” at the end"; shown: add.hovered }
                }
            }
        }
    }
    MenuTree { id: menu }
}
