import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Interchange

/// How text is divided into slides.
ColumnLayout {
    id: root
    property bool twoTexts: true
    readonly property var o: Interchange.options.lyrics
    Layout.fillWidth: true
    spacing: DS.space.s
    Field { title: "Lines per slide"; Counter { label: "Lines per slide"; value: root.o.linesPerSlide; from: 0; to: 12; words: v => v === 0 ? "As written" : String(v); onPicked: v => Interchange.set("lyrics.linesPerSlide", v) } }
    component Switch: Toggle { property string name; Layout.fillWidth: true; Layout.minimumHeight: DS.height.control; checked: root.o[name]; onToggled: Interchange.set("lyrics." + name, checked) }
    Switch { text: "Recognise group names"; name: "recognisesGroups" }
    Switch { text: "Two languages"; name: "twoLanguages" }
    Field {
        visible: root.o.twoLanguages; title: "Divide"
        DropMenu {
            readonly property var now: Pages.pairings.find(p => p.id === root.o.pairing) || Pages.pairings[0]
            text: now.title; tip: now.help
            menu: DSMenu { Repeater { model: Pages.pairings.filter(p => root.twoTexts || p.id !== "separate"); DSMenuItem { required property var modelData; text: modelData.title; checkable: true; checked: modelData.id === root.o.pairing; onTriggered: Interchange.set("lyrics.pairing", modelData.id) } } }
        }
    }
    Field {
        visible: root.o.twoLanguages; title: "Text boxes"
        RowLayout {
            Layout.preferredWidth: 190; Layout.maximumWidth: 190; spacing: DS.space.s
            component Name: TextBox { property string name; Layout.fillWidth: true; Layout.preferredWidth: 1; text: root.o[name] || ""; Accessible.name: placeholderText + " text box"; onTextEdited: Interchange.set("lyrics." + name, text); Tip { text: "A theme styles boxes by these names"; shown: parent.hovered && !parent.activeFocus } }
            Name { name: "firstBox"; placeholderText: "First" }
            Name { name: "secondBox"; placeholderText: "Second" }
        }
    }
    Field { title: "Style"; ThemeMenu { path: "lyricTheme"; choice: Interchange.options.lyricTheme } }
}
