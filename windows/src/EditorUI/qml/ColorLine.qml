import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// A colour with its number.
RowLayout {
    id: root
    required property string label
    property var sheet
    property string key
    property bool withOpacity: true
    Layout.fillWidth: true
    spacing: DS.space.s
    SheetColor { id: dot; label: root.label; sheet: root.sheet; key: root.key; withOpacity: root.withOpacity }
    Text { Layout.fillWidth: true; text: dot.color === undefined ? "Several colours" : dot.color.toString().slice(-6).toUpperCase().padStart(7, "#"); font: DS.small; color: DS.ink3; elide: Text.ElideRight }
}
