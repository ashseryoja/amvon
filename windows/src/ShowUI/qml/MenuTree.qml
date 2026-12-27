import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design
import Amvon.ShowUI

/// A menu that comes from `Menus` when it is opened: `menu.show("slide", key)` at the pointer, or `menu.show("view", null, button)` under a button.
DSMenu {
    id: root
    property var rows: []
    function show(name, what, button) {
        fill(Menus.rows(name, what === undefined ? null : what))
        if (count === 0) return
        if (button) popup(button, 0, button.height + 4); else popup()
    }
    function fill(list) {
        while (count > 0) { const i = itemAt(0), m = i ? i.subMenu : null; if (m) { removeMenu(m); m.destroy() } else { takeItem(0).destroy() } }
        for (const r of list) {
            if (r.kind === "line") addItem(line.createObject(root.contentItem))
            else if (r.kind === "head") addItem(head.createObject(root.contentItem, { text: r.title }))
            else if (r.kind === "menu") addMenu(tree().createObject(root, { title: r.title, symbol: r.symbol, enabled: r.enabled, rows: r.items }))
            else addItem(item.createObject(root.contentItem, { text: r.title, symbol: r.symbol, dot: r.dot, enabled: r.enabled, danger: r.danger, checkable: r.checkable, checked: r.checked, code: r.id }))
        }
    }
    function tree() { return Qt.createComponent("MenuTree.qml") }
    // The menus inside are filled when somebody looks into them.
    onAboutToShow: if (count === 0 && rows.length) fill(rows)
    Component { id: line; DSMenuSeparator {} }
    Component { id: head; MenuItem { enabled: false; implicitHeight: 24; padding: 0; indicator: null; arrow: null; implicitWidth: words.implicitWidth + 24; background: null; contentItem: Item { Text { id: words; x: 10; anchors.verticalCenter: parent.verticalCenter; text: parent.parent.text; font: DS.caption; color: DS.ink3 } } } }
    Component { id: item; DSMenuItem { property int code: -1; onTriggered: Menus.run(code) } }
}
