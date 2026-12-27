import QtQuick
import QtQuick.Controls.Basic

/// A menu of ours: for buttons (`menu.popup(button, 0, button.height + 4)`) and right clicks (`menu.popup()`). Sub-menus are DSMenu inside DSMenu.
Menu {
    id: root
    property real minimumWidth: 180
    /// The sub-menu's icon in its parent, when it is one.
    property string symbol
    padding: 5
    margins: 8
    overlap: 4
    cascade: true
    font: DS.body
    implicitWidth: { let w = minimumWidth; for (let i = 0; i < count; ++i) { const it = itemAt(i); if (it) w = Math.max(w, it.implicitWidth + 10) } return Math.min(w, 420) }
    delegate: DSMenuItem {}
    background: Rectangle { color: DS.popup; radius: DS.radius.m; border.color: DS.line2 }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: DS.quick / 2 } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: DS.quick / 2 } }
    contentItem: ListView {
        implicitHeight: contentHeight; model: root.contentModel; currentIndex: root.currentIndex; interactive: height < contentHeight; clip: true
        ScrollBar.vertical: SlimScrollBar {}
    }
}
