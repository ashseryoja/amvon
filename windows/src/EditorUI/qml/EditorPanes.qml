import QtCore
import QtQuick
import Amvon.Core
import Amvon.Design

/// Canvas with its tools, and the inspector with the list of objects. `extra`: more buttons over the canvas.
Item {
    id: root
    property var editor: null
    property alias extra: bar.extra
    readonly property alias canvas: canvas
    Settings { id: kept; category: "editor"; property real inspectorWidth: 292 }
    /// When a field is done and lets the keys go, the canvas takes them: arrows move the object, undo works.
    Connections {
        target: root.Window.window; enabled: root.visible
        property Item last: null
        function onActiveFocusItemChanged() {
            const now = root.Window.window.activeFocusItem, was = last
            last = now
            // They went to something around the field, not to another one. A pop-up keeps its own.
            if (now && root.holds(root, was) && root.holds(now, was)) Qt.callLater(root.takeKeys, now)
        }
    }
    function holds(outer, inner) { for (let p = inner; p; p = p.parent) if (p.parent === outer) return true; return false }
    function takeKeys(from) { const w = root.Window.window; if (w && w.activeFocusItem === from) canvas.forceActiveFocus() }
    CanvasBar { id: bar; editor: root.editor; anchors { left: parent.left; right: line.left } }
    Hairline { id: under; anchors { left: parent.left; right: line.left; top: bar.bottom } }
    SlideCanvas {
        id: canvas
        anchors { left: parent.left; right: line.left; top: under.bottom; bottom: parent.bottom }
        clip: true; focus: true
        design: DS
        editor: root.editor
        Accessible.role: Accessible.Graphic; Accessible.name: "Slide"
        onMenuWanted: (at, items) => { if (items.length) menu.show(items); else words.popup() }
        // Shortcuts of the canvas work at once.
        Component.onCompleted: forceActiveFocus()
        ListMenu { id: menu; onChosen: id => canvas.choose(id) }
        TextMenu { id: words; field: canvas }
    }
    Hairline { id: line; vertical: true; anchors { right: inspector.left; top: parent.top; bottom: parent.bottom } }
    ResizeGap { z: 1; anchors { horizontalCenter: line.horizontalCenter; top: parent.top; bottom: parent.bottom } inverted: true; value: inspector.width; from: 270; to: 420; onDragged: v => kept.inspectorWidth = v }
    // The canvas keeps room for itself in a narrow window.
    InspectorColumn { id: inspector; editor: root.editor; anchors { right: parent.right; top: parent.top; bottom: parent.bottom } width: Math.max(270, Math.min(kept.inspectorWidth, root.width - 361)) }
}
