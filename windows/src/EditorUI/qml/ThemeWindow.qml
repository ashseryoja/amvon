import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design

/// The window with the themes: themes and their slides on the left, the same canvas and inspectors as for presentations.
Item {
    id: root
    readonly property real preferredWidth: 1000
    readonly property real preferredHeight: 680
    readonly property alias editor: desk.editor
    readonly property alias desk: desk
    // Closing the window writes down what is still being typed.
    Window.onVisibilityChanged: if (Window.visibility === Window.Hidden) desk.save()
    ThemeDesk { id: desk }
    EmptyState {
        visible: desk.names.length === 0; anchors.fill: parent; symbol: "paintpalette"; title: "No themes yet"; hint: "A theme keeps fonts, places and colours, ready to put on any presentation."
        DSButton { kind: "primary"; text: "New theme"; onClicked: desk.create() }
    }
    Item {
        visible: desk.names.length > 0; anchors.fill: parent
        ColumnLayout {
            id: side
            width: 220; height: parent.height; spacing: 0
            PanelHeader { title: "Themes"; IconButton { symbol: "plus"; label: "New theme"; onClicked: desk.create() } }
            ListView {
                id: list
                Layout.fillWidth: true; Layout.leftMargin: DS.space.m; Layout.rightMargin: DS.space.m; Layout.preferredHeight: Math.min(contentHeight + DS.space.m, 220)
                clip: true; spacing: 2; boundsBehavior: Flickable.StopAtBounds
                model: desk.names
                ScrollBar.vertical: SlimScrollBar {}
                WheelScroll { flickable: list }
                delegate: ListRow {
                    id: row
                    required property string modelData
                    width: ListView.view.width
                    selected: modelData === desk.current
                    Accessible.name: modelData
                    onClicked: desk.open(modelData)
                    Symbol { name: "paintpalette"; size: 15; color: DS.ink3 }
                    Text { Layout.fillWidth: true; text: row.modelData; font: DS.body; color: row.inkColor; elide: Text.ElideMiddle }
                    TapHandler { parent: row; acceptedButtons: Qt.RightButton; onTapped: { menu.theme = row.modelData; menu.show([{ id: "rename", title: "Rename…" }, { id: "copy", title: "Duplicate" }, { id: "reveal", title: "Show in File Explorer" }, { line: true }, { id: "delete", title: "Delete…", danger: true }]) } }
                }
                CommandMenu {
                    id: menu
                    property string theme
                    onChosen: id => {
                        if (id === "rename") naming.ask(theme); else if (id === "copy") desk.duplicate(theme); else if (id === "reveal") desk.reveal(theme)
                        else { const n = theme; ask.ask("Delete “" + n + "”?", desk.warning(n), "Move to Recycle Bin", () => desk.remove(n)) }
                    }
                }
            }
            Hairline {}
            SlideColumn { Layout.fillWidth: true; Layout.fillHeight: true; editor: desk.editor }
            Text { visible: desk.problem !== ""; Layout.fillWidth: true; Layout.margins: DS.space.l; text: desk.problem; font: DS.small; color: DS.bad; wrapMode: Text.Wrap }
        }
        Hairline { id: line; vertical: true; x: side.width; height: parent.height }
        EditorPanes {
            anchors { left: line.right; right: parent.right } height: parent.height
            editor: desk.editor
            extra: DSButton {
                id: use
                kind: "outline"; text: "Apply"; symbol: "chevron.down"; LayoutMirroring.enabled: true; LayoutMirroring.childrenInherit: true; tip: "Put this look on the open presentation"; Accessible.name: "Apply this look"
                onClicked: apply.show(desk.presentation ? [{ line: true, title: desk.presentation }, { id: "chosen", title: desk.chosen === 1 ? "To the chosen slide" : "To " + desk.chosen + " chosen slides", enabled: desk.chosen > 0 }, { id: "all", title: "To the whole presentation" }] : [{ id: "", title: "Open a presentation in Show first", enabled: false }], use)
                CommandMenu { id: apply; onChosen: id => desk.apply(id === "chosen") }
            }
        }
    }
    NameDialog { id: naming; heading: "Rename theme"; onNamed: n => desk.rename(menu.theme, n) }
    Ask { id: ask }
}
