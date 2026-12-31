import QtQuick
import QtQuick.Controls.Basic

/// A colour to choose: a click opens a picker with a field, hue, opacity, numbers, a pipette for the screen and colours used lately.
/// `ColorWell { label: "Outline colour"; color: model.color; onPicked: c => model.color = c }`. `color` is undefined when the chosen things have several.
AbstractButton {
    id: root
    property string label: "Colour"
    property var color: "#ffffff"
    property bool withOpacity: true
    /// The picker opens beside its button, so that a narrow panel stays in sight.
    property bool beside: false
    readonly property bool isOpen: list.item ? list.item.visible : false
    signal picked(color color)
    implicitWidth: DS.height.control; implicitHeight: DS.height.control
    opacity: enabled ? 1 : 0.35
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.Button
    Accessible.name: label
    onClicked: { list.active = true; list.item.start(color === undefined || color === null ? DS.ink : typeof color === "string" ? Qt.color(color) : color) }
    contentItem: Item { Swatch { anchors.centerIn: parent; color: root.color } }
    background: Rectangle { radius: height / 2; color: root.hovered || root.isOpen ? DS.pressed : "transparent"; border.color: DS.line3; border.width: root.visualFocus ? 1 : 0 }
    Tip { text: root.label; shown: root.hovered && !root.isOpen }
    Loader {
        id: list
        active: false
        sourceComponent: Popover {
            function start(c) { editor.start(c); open() }
            anchor: root
            x: root.beside ? -width - DS.space.m : Math.round((root.width - width) / 2)
            y: root.beside ? Math.round((root.height - height) / 2) : root.height + 8
            padding: DS.space.l
            onClosed: if (Colors.isOwn(editor.now)) Fonts.remember(editor.now)
            contentItem: ColorEditor { id: editor; withOpacity: root.withOpacity; onPicked: c => root.picked(c) }
        }
    }
}
