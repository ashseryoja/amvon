import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design
import Amvon.Interchange

/// A style for new slides. `path`: the setting it belongs to.
DropMenu {
    id: root
    required property string path
    property var choice
    symbol: "paintpalette"; tip: "Style"
    text: { Interchange.themes; return Interchange.themeTitle(choice || {}) }
    onClicked: Interchange.loadThemes()
    menu: DSMenu {
        id: list
        DSMenuItem { text: "Plain"; checkable: true; checked: !root.choice; onTriggered: Interchange.setTheme(root.path, "", "") }
        DSMenuSeparator { visible: Interchange.themes.length > 0; height: visible ? implicitHeight : 0 }
        Instantiator {
            model: Interchange.themes.filter(t => t.slides.length === 1)
            delegate: DSMenuItem { required property var modelData; text: modelData.title; checkable: true; checked: !!root.choice && root.choice.theme === modelData.name; onTriggered: Interchange.setTheme(root.path, modelData.name, modelData.slides[0].id) }
            onObjectAdded: (i, o) => list.insertItem(2 + i, o)
            onObjectRemoved: (i, o) => list.removeItem(o)
        }
        Instantiator {
            model: Interchange.themes.filter(t => t.slides.length > 1)
            delegate: DSMenu {
                id: below
                required property var modelData
                title: modelData.title
                Repeater {
                    model: below.modelData.slides
                    DSMenuItem { required property var modelData; text: modelData.name; checkable: true; checked: !!root.choice && root.choice.slideID === modelData.id; onTriggered: Interchange.setTheme(root.path, below.modelData.name, modelData.id) }
                }
            }
            onObjectAdded: (i, o) => list.addMenu(o)
            onObjectRemoved: (i, o) => list.removeMenu(o)
        }
    }
}
