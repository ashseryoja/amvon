import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design

/// A round swatch that opens the colour popover.
AbstractButton {
    id: root
    required property string label
    property var sheet
    property string key
    property var color: sheet ? sheet.now[key] : undefined
    property bool alpha: true
    signal picked(color color)
    onPicked: c => { if (sheet) sheet.set(key, c) }
    implicitWidth: DS.height.control; implicitHeight: DS.height.control
    opacity: enabled ? 1 : 0.35
    focusPolicy: Qt.TabFocus
    Accessible.name: label
    onClicked: { editor.start(color === undefined ? DS.ink : color); pop.open() }
    contentItem: Item { Swatch { anchors.centerIn: parent; color: root.color } }
    background: Rectangle { radius: height / 2; color: root.hovered || pop.visible ? DS.pressed : "transparent"; border.color: DS.line3; border.width: root.visualFocus ? 1 : 0 }
    Tip { text: root.label; shown: root.hovered && !pop.visible }
    SidePopover { id: pop; anchor: root; padding: DS.space.l; onClosed: if (Colors.isOwn(editor.now)) Fonts.remember(editor.now); contentItem: ColorEditor { id: editor; alpha: root.alpha; onPicked: c => root.picked(c) } }
}
