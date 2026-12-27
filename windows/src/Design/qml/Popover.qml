import QtQuick
import QtQuick.Controls.Basic

/// A small panel that hangs on a button: put it inside the button's parent and `open()` it. It stays within the window.
Popup {
    id: root
    property Item anchor: parent
    /// Opens above the anchor instead of below.
    property bool above: false
    parent: anchor
    x: anchor ? Math.round((anchor.width - width) / 2) : 0
    y: anchor ? (above ? -height - 8 : anchor.height + 8) : 0
    margins: 10
    padding: DS.space.xl
    modal: false; focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    background: Rectangle { color: DS.popup; radius: DS.radius.l; border.color: DS.line2 }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: DS.quick } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: DS.quick } }
}
