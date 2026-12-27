import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design
import Amvon.LiveTools

/// Media for a step: from the bins, or any file.
AbstractButton {
    id: root
    required property MacroEdit edit
    required property Questions questions
    property string step
    property var field: ({})
    implicitHeight: DS.height.control; implicitWidth: 150
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.ComboBox; Accessible.name: field.label || ""; Accessible.description: field.shown || ""
    onClicked: { bins.model = edit.bins(field.audio === true); menu.popup(root, 0, root.height + 4) }
    contentItem: Item {
        Text { anchors { left: parent.left; leftMargin: DS.space.m; right: arrow.left; rightMargin: 4; verticalCenter: parent.verticalCenter } text: root.field.shown || "Choose…"; font: DS.body; color: root.field.shown ? DS.ink : DS.ink4; elide: Text.ElideMiddle }
        Symbol { id: arrow; anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter } name: "chevron.up.chevron.down"; size: 13; color: DS.ink3 }
    }
    background: Rectangle { radius: DS.radius.s; color: root.hovered ? DS.hover : DS.well; border.color: root.visualFocus || menu.visible ? DS.line3 : DS.line }
    DSMenu {
        id: menu
        minimumWidth: root.width
        Instantiator {
            id: bins
            model: []
            delegate: DSMenu {
                id: bin
                required property var modelData
                title: modelData.title; symbol: root.field.audio ? "music.note.list" : "photo.on.rectangle"
                Instantiator {
                    model: bin.modelData.items
                    delegate: DSMenuItem { required property var modelData; text: modelData.title; checkable: true; checked: modelData.path === root.field.value; onTriggered: root.edit.setMedia(root.step, modelData.value) }
                    onObjectAdded: (i, o) => bin.insertItem(i, o)
                    onObjectRemoved: (i, o) => bin.removeItem(o)
                }
            }
            onObjectAdded: (i, o) => menu.insertMenu(i, o)
            onObjectRemoved: (i, o) => menu.removeMenu(o)
        }
        DSMenuItem { text: "Choose a file…"; symbol: "folder"; onTriggered: root.questions.media(root.field.audio === true, f => root.edit.setMediaFile(root.step, f)) }
    }
}
