import QtQuick
import QtQuick.Controls.Basic
import Amvon.Core
import Amvon.Design
import Amvon.Interchange

/// Everything about the translations, and what is needed rarely.
MoreMenu {
    id: root
    menu: DSMenu {
        id: list
        minimumWidth: 240
        DSMenuItem { text: "Save " + Bible.title + " as presentation"; enabled: Bible.hasVerses; onTriggered: Bible.save() }
        DSMenuItem { text: "Copy " + Bible.title; key: Fonts.main + "C"; enabled: Bible.hasVerses; onTriggered: { Bible.gather(false); Bible.copy() } }
        DSMenuItem { text: "Select several places"; enabled: Bible.hasVerses && !Bible.gathering; onTriggered: Bible.gather(true) }
        DSMenuItem { text: "Change the look…"; onTriggered: Bible.editsLook = true }
        DSMenuSeparator {}
        DSMenu {
            title: "Text"
            Repeater { model: Bible.shelf; DSMenuItem { required property var modelData; text: modelData.name; checkable: true; checked: modelData.id === Bible.firstID; onTriggered: Bible.useText(modelData.id) } }
        }
        DSMenu {
            title: "Second text on the slides"
            enabled: Bible.shelf.length > 1
            DSMenuItem { text: "None"; checkable: true; checked: Bible.secondID === ""; onTriggered: Bible.useSecondText("") }
            Repeater { model: Bible.shelf.filter(b => b.id !== Bible.firstID); DSMenuItem { required property var modelData; text: modelData.name; checkable: true; checked: modelData.id === Bible.secondID; onTriggered: Bible.useSecondText(modelData.id) } }
        }
        DSMenuSeparator {}
        DSMenuItem { text: "Get another text from a website…"; onTriggered: Bible.site.start() }
        DSMenuItem { text: "Open a file…"; onTriggered: Bible.chooseFile() }
        DSMenuItem { text: "Open a folder…"; onTriggered: Bible.chooseFolder() }
        DSMenuItem { visible: Bible.firstSite !== ""; height: visible ? implicitHeight : 0; text: "Check for changes on " + Bible.firstSite + "…"; onTriggered: Bible.site.checkFirst() }
        DSMenu {
            title: "Remove"
            Repeater { model: Bible.shelf; DSMenuItem { required property var modelData; text: modelData.name + "…"; onTriggered: ask.ask("Remove “" + modelData.name + "”?", "The text goes to the Recycle Bin. Presentations made from it stay.", "Remove", () => Bible.removeText(modelData.id)) } }
        }
    }
    Ask { id: ask }
}
