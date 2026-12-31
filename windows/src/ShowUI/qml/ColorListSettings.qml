import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.ShowUI

/// Names, colours and keys offered for groups; the same without keys for slide labels.
ColumnLayout {
    id: root
    property alias of: list.of
    property string hint
    property string noun
    readonly property bool hasKeys: of === "groups"
    readonly property var letters: [{ value: "", title: "No key" }].concat(Array.from({ length: 26 }, (_, i) => String.fromCharCode(65 + i)).map(l => ({ value: l, title: l })))
    spacing: DS.space.m
    NamedColors { id: list }
    Text { Layout.fillWidth: true; text: root.hint; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap }
    Column {
        Layout.fillWidth: true
        spacing: DS.space.s
        Repeater {
            model: list
            RowLayout {
                id: row
                required property int index
                required property string name
                required property color color
                required property string letter
                required property bool clash
                width: parent.width; spacing: DS.space.m
                ColorWell { color: row.color; withOpacity: false; label: "Colour of " + row.name; onPicked: c => list.setColor(row.index, c) }
                TextBox { Layout.fillWidth: true; Accessible.name: "Name"; placeholderText: "Name"; text: row.name; onEditingFinished: if (text !== row.name) list.setName(row.index, text) }
                Item { visible: root.hasKeys; implicitWidth: 84; implicitHeight: DS.height.control; Choice { look: "pill"; items: root.letters; value: row.letter; onPicked: v => list.setKey(row.index, v) } }
                Item { visible: root.hasKeys; implicitWidth: 16; implicitHeight: 16; Symbol { visible: row.clash; anchors.centerIn: parent; name: "exclamationmark.triangle"; size: 15; color: DS.warn; HoverHandler { id: over } Tip { text: "Another group uses this key too"; shown: over.hovered } } }
                RowLayout {
                    spacing: 2
                    IconButton { symbol: "chevron.up"; label: "Move up"; enabled: row.index > 0; onClicked: list.move(row.index, -1) }
                    IconButton { symbol: "chevron.down"; label: "Move down"; enabled: row.index < list.count - 1; onClicked: list.move(row.index, 1) }
                    IconButton { symbol: "trash"; label: "Remove " + row.name; onClicked: list.remove(row.index) }
                }
            }
        }
    }
    DSButton { kind: "outline"; text: "Add " + root.noun; onClicked: list.add() }
}
