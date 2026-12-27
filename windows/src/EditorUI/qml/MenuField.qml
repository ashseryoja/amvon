import QtQuick
import Amvon.Design

/// A choice whose list is made when it opens. `items: () => [{id, title, …}]`, `onChosen: id => …`
FieldFace {
    id: root
    property var items
    signal chosen(string id)
    isOpen: menu.visible
    onClicked: menu.show(items(), root)
    Keys.onDownPressed: menu.show(items(), root)
    CommandMenu { id: menu; onChosen: id => root.chosen(id) }
}
