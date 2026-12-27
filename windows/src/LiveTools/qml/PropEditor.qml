import QtQuick
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.LiveTools

RowLayout {
    id: root
    property alias prop: edited.prop
    required property Questions questions
    spacing: 0
    SlideEdit { id: edited }
    ColumnLayout {
        Layout.fillWidth: true; Layout.fillHeight: true; Layout.margins: DS.space.xl
        spacing: DS.space.m
        SlideCanvas { edit: edited; Layout.fillWidth: true }
        RowLayout {
            spacing: DS.space.xs
            IconButton {
                id: plus
                symbol: "plus"; label: "Add to this prop"; onClicked: adding.popup(plus, 0, plus.height + 4)
                DSMenu {
                    id: adding
                    DSMenuItem { text: "Text"; symbol: "textformat"; onTriggered: edited.addText() }
                    DSMenu {
                        title: "Shape"; symbol: "square.on.circle"
                        DSMenuItem { text: "Rectangle"; symbol: "rectangle"; onTriggered: edited.addShape(0) }
                        DSMenuItem { text: "Ellipse"; symbol: "circle"; onTriggered: edited.addShape(1) }
                        DSMenuItem { text: "Rounded rectangle"; symbol: "app"; onTriggered: edited.addShape(2) }
                    }
                    DSMenuItem { text: "Picture…"; symbol: "photo"; onTriggered: root.questions.picture(f => edited.addPicture(f)) }
                }
            }
            IconButton { visible: edited.index >= 0; symbol: "square.3.layers.3d.top.filled"; label: "Move forward"; enabled: edited.index < edited.objects.length - 1; onClicked: edited.shift(1) }
            IconButton { visible: edited.index >= 0; symbol: "square.3.layers.3d.bottom.filled"; label: "Move back"; enabled: edited.index > 0; onClicked: edited.shift(-1) }
            IconButton { visible: edited.index >= 0; symbol: "trash"; label: "Remove from the prop"; onClicked: edited.removeObject() }
            Item { Layout.fillWidth: true }
            DSButton { visible: Tools.hasSlideEditor; text: "Open in slide editor"; kind: "outline"; onClicked: edited.openInEditor() }
            DSButton { text: edited.isLive ? "Hide" : "Show"; kind: edited.isLive ? "live" : "outline"; onClicked: Tools.showProp(edited.prop, !edited.isLive) }
        }
        Item { Layout.fillHeight: true }
    }
    Hairline { vertical: true; Layout.fillHeight: true }
    ScrollColumn {
        Layout.preferredWidth: 272; Layout.fillHeight: true
        spacing: DS.space.m; inset: DS.space.l
        Select {
            visible: edited.objects.length > 0; Layout.fillWidth: true; Accessible.description: "What to change"
            items: [{ value: "", title: "Whole prop" }].concat(edited.objects); value: edited.selected; onPicked: v => edited.selected = v
        }
        Loader { Layout.fillWidth: true; visible: active; active: edited.index >= 0; sourceComponent: ElementFields { edit: edited; questions: root.questions } }
        ColumnLayout {
            visible: edited.index < 0; spacing: DS.space.m
            SectionLabel { text: "Prop" }
            TextBox { Layout.fillWidth: true; placeholderText: "Name"; Accessible.name: "Name"; text: edited.name; onTextEdited: edited.name = text }
            CollectionChoice { Layout.fillWidth: true; collection: edited.collection; known: Tools.propCollections; questions: root.questions; onTaken: c => edited.collection = c }
            SectionLabel { text: "Transition"; Layout.topMargin: DS.space.m }
            TransitionFields { value: edited.transition; onTaken: v => edited.transition = v }
            OptionalLength { title: "Hide by itself"; value: edited.hidesAfter; onTaken: v => edited.hidesAfter = v }
        }
    }
}
