import QtQuick
import Amvon.Core
import Amvon.Design

/// All commands of the app, by menu. Read again every time it opens, so that names and states are current.
DSMenu {
    id: root
    property var menus: []
    onAboutToShow: menus = App.ui.menus
    Instantiator {
        model: root.menus
        delegate: DSMenu {
            id: sub
            required property var modelData
            title: modelData.menu
            Instantiator {
                model: sub.modelData.items
                delegate: DSMenuItem { required property var modelData; readonly property bool line: modelData.title === "-"; text: line ? "" : modelData.title; key: modelData.key; enabled: modelData.enabled && !line; implicitHeight: line ? 9 : 28; onTriggered: App.ui.activate(modelData.id) }
                onObjectAdded: (i, o) => sub.insertItem(i, o)
                onObjectRemoved: (i, o) => sub.removeItem(o)
            }
        }
        onObjectAdded: (i, o) => root.insertMenu(i, o)
        onObjectRemoved: (i, o) => root.removeMenu(o)
    }
}
