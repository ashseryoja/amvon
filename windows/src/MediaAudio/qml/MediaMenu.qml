import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design
import Amvon.MediaAudio

/// A menu whose rows come from `Media` when it opens: `menu.show("item", id)` at the pointer, or `menu.show("places", "", button)` under a button. Questions and names it needs are asked by itself.
DSMenu {
    id: root
    property var rows: []
    /// The menu all of these belong to.
    property MediaMenu master: null
    function show(name, what, button) {
        fill(Media.rows(name, what || ""))
        if (count === 0) return
        if (button) popup(button, 0, button.height + 4); else popup()
    }
    function choose(code) {
        if (master) { master.choose(code); return }
        const q = Media.run(code)
        if (q.wantsName) names.createObject(root.parent).ask(q.title, q.value, q.action, name => Media.answer(q.id, name))
        else if (q.title) questions.createObject(root.parent).ask(q.title, q.detail, q.action, () => Media.answer(q.id))
    }
    function fill(list) {
        while (count > 0) { const i = itemAt(0), m = i ? i.subMenu : null; if (m) { removeMenu(m); m.destroy() } else takeItem(0).destroy() }
        for (const r of list) {
            if (r.kind === "line") addItem(line.createObject(root.contentItem))
            else if (r.kind === "head") addItem(head.createObject(root.contentItem, { text: r.title }))
            else if (r.kind === "menu") addMenu(tree().createObject(root, { title: r.title, symbol: r.symbol, enabled: r.enabled, rows: r.items, master: root.master || root }))
            else addItem(item.createObject(root.contentItem, { text: r.title, symbol: r.symbol, enabled: r.enabled, danger: r.danger, checkable: r.checkable, checked: r.checked, code: r.id }))
        }
    }
    function tree() { return Qt.createComponent("MediaMenu.qml") }
    // The menus inside are filled when somebody looks into them.
    onAboutToShow: if (count === 0 && rows.length) fill(rows)
    Component { id: line; DSMenuSeparator {} }
    Component { id: head; MenuItem { enabled: false; implicitHeight: 24; padding: 0; indicator: null; arrow: null; implicitWidth: words.implicitWidth + 24; background: null; contentItem: Item { Text { id: words; x: 10; anchors.verticalCenter: parent.verticalCenter; text: parent.parent.text; font: DS.caption; color: DS.ink3 } } } }
    Component { id: item; DSMenuItem { property int code: -1; onTriggered: root.choose(code) } }
    Component { id: names; NameAsk { onClosed: destroy() } }
    Component { id: questions; Ask { onClosed: destroy() } }
}
