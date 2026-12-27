import QtCore
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design

/// Rarer properties, folded away until needed and remembered. The summary tells what is set inside without opening it.
ColumnLayout {
    id: root
    property string title
    property string summary
    property bool isOpen: String(kept.value("more/" + title, false)) === "true"
    default property Component content
    Layout.fillWidth: true
    spacing: DS.space.l
    Settings { id: kept; category: "editor" }
    AbstractButton {
        id: head
        Layout.fillWidth: true
        implicitHeight: DS.height.control; padding: 0
        focusPolicy: Qt.TabFocus
        Accessible.name: root.title + (root.isOpen ? ", open" : root.summary ? ", folded, " + root.summary : ", folded")
        onClicked: { root.isOpen = !root.isOpen; kept.setValue("more/" + root.title, root.isOpen) }
        contentItem: RowLayout {
            spacing: DS.space.m
            Text { text: root.title; font: DS.body; color: DS.ink }
            Text { Layout.fillWidth: true; horizontalAlignment: Text.AlignRight; opacity: root.isOpen ? 0 : 1; text: root.summary; font: DS.small; color: DS.ink3; elide: Text.ElideMiddle }
            Symbol { name: "chevron.right"; size: 12; color: DS.ink3; rotation: root.isOpen ? 90 : 0; Behavior on rotation { NumberAnimation { duration: DS.quick } } }
        }
        background: Rectangle { color: "transparent"; radius: DS.radius.s; border.color: DS.line3; border.width: head.visualFocus ? 1 : 0 }
    }
    Loader { active: root.isOpen; visible: active; Layout.fillWidth: true; Layout.bottomMargin: DS.space.l; sourceComponent: root.content }
}
