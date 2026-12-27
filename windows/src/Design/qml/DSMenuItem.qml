import QtQuick
import QtQuick.Controls.Basic

/// `text`, `symbol`, `key` (the shortcut as people read it), `danger`, `dot` (a colour before the name), `checkable`/`checked`.
MenuItem {
    id: root
    property string symbol: subMenu && subMenu.symbol ? subMenu.symbol : ""
    property string key
    property bool danger: false
    property color dot: "transparent"
    implicitHeight: 28
    implicitWidth: words.implicitWidth + (key ? keys.implicitWidth + 24 : 0) + 58
    padding: 0
    font: DS.body
    opacity: enabled ? 1 : 0.35
    indicator: null
    arrow: null
    readonly property color inkColor: danger ? DS.bad : DS.ink
    contentItem: Item {
        Symbol { x: 8; anchors.verticalCenter: parent.verticalCenter; visible: root.checkable ? root.checked : root.symbol !== ""; name: root.checkable ? "checkmark" : root.symbol; size: 14; color: root.danger ? DS.bad : DS.ink2 }
        Rectangle { x: 10; anchors.verticalCenter: parent.verticalCenter; visible: root.dot.a > 0 && !root.checked; width: 10; height: 10; radius: 5; color: root.dot }
        Text { id: words; x: 30; anchors.verticalCenter: parent.verticalCenter; text: root.text; font: root.font; color: root.inkColor; elide: Text.ElideRight; width: Math.min(implicitWidth, root.width - 44 - (root.key ? keys.implicitWidth + 12 : 0)) }
        Text { id: keys; anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } visible: root.key !== "" && !root.subMenu; text: root.key; font: DS.small; color: DS.ink3 }
        Symbol { anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter } visible: !!root.subMenu; name: "chevron.right"; size: 12; color: DS.ink3 }
    }
    background: Rectangle { radius: 6; color: root.highlighted && root.enabled ? DS.pressed : "transparent" }
}
