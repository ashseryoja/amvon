import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design
import Amvon.Screens

/// One of the menus of `Setup`, made anew each time it opens. `show(button)` below a button, `here(argument)` at the pointer.
DSMenu {
    id: root
    required property string name
    property string argument
    function show(item) { minimumWidth = Math.max(180, item.width); fill(); popup(item, 0, item.height + 4) }
    function here(a) { argument = a; fill(); popup() }
    function fill() {
        while (count > 0) { const m = menuAt(0); if (m) removeMenu(m); else removeItem(itemAt(0)) }
        add(root, Setup.menu(name, argument))
    }
    function add(menu, entries) {
        for (const e of entries) {
            if (e.line) menu.addItem(line.createObject(null))
            else if (e.heading) menu.addItem(heading.createObject(null, { text: e.title }))
            else if (e.items.length > 0) { const m = below.createObject(null, { title: e.title }); add(m, e.items); menu.addMenu(m) }
            else menu.addItem(choice.createObject(null, { text: e.title, enabled: e.enabled, danger: e.danger, checkable: e.choice, checked: e.on, number: e.id }))
        }
    }
    Component { id: line; DSMenuSeparator {} }
    Component {
        id: heading
        MenuItem {
            id: words
            enabled: false; implicitHeight: 24; implicitWidth: caption.implicitWidth + 40; padding: 0
            indicator: null; arrow: null; background: null
            contentItem: Item { Text { id: caption; x: 30; anchors { bottom: parent.bottom; bottomMargin: 4 } text: words.text; font: DS.caption; color: DS.ink3 } }
        }
    }
    Component { id: choice; DSMenuItem { property int number; onTriggered: Setup.pick(number) } }
    Component { id: below; DSMenu {} }
}
