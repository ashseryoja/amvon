import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// A row that can be ticked. `onPicked` turns it over.
ListRow {
    id: root
    property string title
    property string detail
    property string symbol
    property string tip
    property bool on: false
    signal picked()
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.CheckBox; Accessible.name: detail ? title + " " + detail : title; Accessible.checked: on
    onClicked: picked()
    Tick { on: root.on }
    Symbol { visible: root.symbol !== ""; Layout.preferredWidth: 18; name: root.symbol; size: 14; color: DS.ink3 }
    Text { Layout.fillWidth: true; text: root.title; font: DS.body; color: root.inkColor; elide: Text.ElideRight }
    Text { visible: root.detail !== ""; text: root.detail; font: DS.small; color: DS.ink3 }
    Rectangle { parent: root; anchors.fill: parent; visible: root.visualFocus; radius: DS.radius.s; color: "transparent"; border.color: DS.line3 }
    Tip { parent: root; text: root.tip; shown: root.hovered }
}
