import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Render
import Amvon.Interchange

/// How verses are put together to slides.
ColumnLayout {
    id: root
    signal lookWanted()
    readonly property var o: Interchange.options.scripture
    readonly property bool own: Bible.look.own
    readonly property bool two: Bible.secondID !== ""
    readonly property var references: ({ after: "After the text", before: "Before the text", box: "In its own box", none: "Off" })
    width: 376; spacing: DS.space.s
    Component.onCompleted: Interchange.loadThemes()
    Rectangle {
        visible: !!picture.slide; Layout.fillWidth: true; Layout.preferredHeight: width / (Interchange.screen.aspect || 16 / 9); Layout.bottomMargin: DS.space.xs
        radius: DS.radius.m; color: DS.bg
        SlideThumbnail { id: picture; anchors.fill: parent; slide: Bible.sample; radius: DS.radius.m; Accessible.role: Accessible.Graphic; Accessible.name: "How the chosen verse will look" }
        Rectangle { anchors.fill: parent; radius: DS.radius.m; color: "transparent"; border.color: DS.line }
    }
    Field { title: "Verses per slide"; Counter { label: "Verses per slide"; value: root.o.versesPerSlide; from: 1; to: 12; onPicked: v => Bible.setOption("versesPerSlide", v) } }
    Field { title: "Divide verses longer than"; Counter { label: "Divide long verses"; value: root.o.longest; from: 0; to: 1000; step: 20; words: v => v === 0 ? "Never" : v + " letters"; onPicked: v => Bible.setOption("longest", v) } }
    component Switch: Toggle { property string name; Layout.fillWidth: true; Layout.minimumHeight: DS.height.control; checked: root.o[name]; onToggled: Bible.setOption(name, checked) }
    Switch { text: "Verse numbers"; name: "numbers" }
    Switch { text: "Each verse on a new line"; name: "newLines" }
    Hairline { Layout.topMargin: DS.space.xs; Layout.bottomMargin: DS.space.xs }
    Toggle { visible: root.own; Layout.fillWidth: true; Layout.minimumHeight: DS.height.control; text: "Reference"; checked: Bible.look.hasReference; onToggled: Bible.look.hasReference = checked }
    Field {
        visible: !root.own; title: "Reference"
        DropMenu {
            text: root.references[root.o.reference] || ""; tip: "Reference"
            menu: DSMenu { Repeater { model: Object.keys(root.references); DSMenuItem { required property string modelData; text: root.references[modelData]; checkable: true; checked: root.o.reference === modelData; onTriggered: Bible.setOption("reference", modelData) } } }
        }
    }
    Switch { visible: root.o.reference !== "none"; text: "Name of the translation"; name: "addsTranslation" }
    Field { visible: root.two; title: "Two texts"; Segments { items: [{ value: false, title: "One above other" }, { value: true, title: "Side by side" }]; value: root.o.sideBySide; onPicked: v => Bible.setOption("sideBySide", v) } }
    Hairline { Layout.topMargin: DS.space.xs; Layout.bottomMargin: DS.space.xs }
    Field { title: "Look"; DSButton { text: root.own ? "Own look…" : "Style of the screen…"; kind: "outline"; tip: "Font, size, colour and place of the verse and of the reference"; onClicked: root.lookWanted() } }
    Field { visible: !root.own; title: "Style"; ThemeMenu { path: "scripture.theme"; choice: root.o.theme } }
    Field {
        visible: !root.own; title: "Text boxes"
        RowLayout {
            Layout.fillWidth: false; Layout.preferredWidth: 200; spacing: DS.space.s
            component Name: TextBox { property string name; Layout.fillWidth: true; Layout.preferredWidth: 1; text: root.o[name] || ""; onTextEdited: Bible.setOption(name, text); Tip { text: "A theme styles boxes by these names"; shown: parent.hovered && !parent.activeFocus } }
            Name { name: "firstBox"; placeholderText: "First" }
            Name { visible: root.two; name: "secondBox"; placeholderText: "Second" }
        }
    }
}
