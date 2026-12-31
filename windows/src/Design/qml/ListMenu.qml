import QtQuick
import QtQuick.Controls.Basic

/// A menu made of plain values when it opens. `menu.show(entries)` at the pointer, `menu.show(entries, button)` under a button; `onChosen: id => …`
/// Entries: `{id, title, symbol, key, dot, enabled, danger, checked}`, where only a choice has `checked`; `{line: true}`; `{heading: "Words"}`; `{title, symbol, items: [...]}` for a menu within.
DSMenu {
    id: root
    signal chosen(var id)
    property var entries: []
    /// The menu all of these belong to.
    property ListMenu master: null
    function show(list, button) {
        fill(list)
        if (count === 0) return
        if (button) { minimumWidth = Math.max(180, button.width); popup(button, 0, button.height + 4) } else { minimumWidth = 180; popup() }
    }
    function choose(id) { if (master) master.choose(id); else chosen(id) }
    function fill(list) {
        while (count > 0) { const i = itemAt(0), m = i ? i.subMenu : null; if (m) { removeMenu(m); m.destroy() } else takeItem(0).destroy() }
        for (const e of list) {
            if (e.line) { if (count > 0) addItem(line.createObject(contentItem)) }
            else if (e.heading) addItem(heading.createObject(contentItem, { text: e.heading }))
            else if (e.items && e.items.length) addMenu(within().createObject(root, { title: e.title, symbol: e.symbol || "", enabled: e.enabled !== false, entries: e.items, master: master || root }))
            else addItem(one.createObject(contentItem, { text: e.title, symbol: e.symbol || "", key: e.key || "", dot: e.dot || "transparent", enabled: e.enabled !== false, danger: e.danger === true, checkable: e.checked !== undefined, checked: e.checked === true, entry: e.id }))
        }
    }
    function within() { return Qt.createComponent("ListMenu.qml") }
    // The menus within are filled when somebody looks into them.
    onAboutToShow: if (count === 0 && entries.length) fill(entries)
    Component { id: line; DSMenuSeparator {} }
    Component { id: heading; MenuItem { id: h; enabled: false; implicitHeight: 24; implicitWidth: words.implicitWidth + 24; padding: 0; indicator: null; arrow: null; background: null; contentItem: Item { Text { id: words; x: 10; anchors.verticalCenter: parent.verticalCenter; text: h.text; font: DS.caption; color: DS.ink3 } } } }
    Component { id: one; DSMenuItem { property var entry; onTriggered: root.choose(entry) } }
}
