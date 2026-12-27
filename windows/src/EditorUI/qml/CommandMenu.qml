import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design

/// A menu made of plain values when it opens: [{id, title, symbol, key, enabled, checked}], {line} or {line, title} for a section, {title, items} for a menu within.
/// `menu.show(list)` opens it at the pointer, `menu.show(list, button)` under a button. `onChosen: id => …`
DSMenu {
    id: root
    signal chosen(string id)
    function show(items, button) {
        while (count > 0) { const m = menuAt(0); if (m) removeMenu(m); else removeItem(itemAt(0)) }
        fill(root, items)
        if (button) { minimumWidth = button.width; popup(button, 0, button.height + 4) } else popup()
    }
    function fill(menu, items) {
        for (const i of items) {
            if (i.line) { if (menu.count > 0) menu.addItem(line.createObject(menu.contentItem)); if (i.title) menu.addItem(section.createObject(menu.contentItem, { text: i.title })) }
            else if (i.items) { const m = inner.createObject(menu, { title: i.title, symbol: i.symbol || "" }); fill(m, i.items); menu.addMenu(m) }
            else menu.addItem(one.createObject(menu.contentItem, { text: i.title, symbol: i.symbol || "", key: i.key || "", enabled: i.enabled !== false, checkable: i.checked !== undefined, checked: i.checked === true, danger: i.danger === true, choice: String(i.id) }))
        }
    }
    readonly property Component one: Component { DSMenuItem { property string choice; onTriggered: root.chosen(choice) } }
    readonly property Component line: Component { DSMenuSeparator {} }
    readonly property Component section: Component { MenuItem { id: s; enabled: false; implicitHeight: 24; implicitWidth: words.implicitWidth + 24; padding: 0; indicator: null; arrow: null; background: null; contentItem: Item { Text { id: words; x: 10; anchors.verticalCenter: parent.verticalCenter; text: s.text; font: DS.caption; color: DS.ink3 } } } }
    readonly property Component inner: Component { DSMenu {} }
}
