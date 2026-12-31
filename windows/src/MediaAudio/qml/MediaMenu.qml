import QtQuick
import Amvon.Design
import Amvon.MediaAudio

/// One of the menus of `Media`: `menu.of("item", id)` at the pointer, or `menu.of("places", "", button)` under a button. Questions and names it needs are asked by itself.
ListMenu {
    id: root
    function of(name, what, button) { show(Media.rows(name, what || ""), button) }
    onChosen: id => {
        const q = Media.run(id)
        if (q.wantsName) names.createObject(root.parent).ask(q.title, q.value, q.action, name => Media.answer(q.id, name))
        else if (q.title) questions.createObject(root.parent).ask(q.title, q.detail, q.action, () => Media.answer(q.id))
    }
    Component { id: names; NameAsk { onClosed: destroy() } }
    Component { id: questions; Ask { onClosed: destroy() } }
}
