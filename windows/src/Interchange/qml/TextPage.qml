import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Interchange

/// Pasted text becomes a presentation. The slides are there while it is typed.
Item {
    id: root
    readonly property var draft: Pages.draft
    readonly property var o: Interchange.options.lyrics
    Component.onCompleted: draft.appear()
    Working { page: "text"; content: page }
    component Editor: ScrollView {
        id: box
        property alias text: field.text
        property string hint
        signal typed(string text)
        Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumHeight: 80
        ScrollBar.vertical: SlimScrollBar { parent: box; anchors { right: parent.right; top: parent.top; bottom: parent.bottom } }
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        contentWidth: availableWidth
        TextArea {
            id: field
            topPadding: DS.space.m; bottomPadding: DS.space.m; leftPadding: DS.space.m; rightPadding: DS.space.m
            wrapMode: TextEdit.Wrap; textFormat: TextEdit.PlainText; selectByMouse: true
            font: DS.body; color: DS.ink; selectionColor: "#ffffff"; selectedTextColor: "#000000"
            placeholderText: box.hint; placeholderTextColor: DS.ink4
            Accessible.name: box.hint
            onTextEdited: box.typed(text)
            Keys.onTabPressed: nextItemInFocusChain().forceActiveFocus()
            Keys.onBacktabPressed: nextItemInFocusChain(false).forceActiveFocus()
            background: null
            ContextMenu.menu: TextMenu { field: field }
        }
        background: Rectangle { radius: DS.radius.s; color: DS.well; border.color: field.activeFocus ? DS.line3 : DS.line }
    }
    Component {
        id: page
        ColumnLayout {
            spacing: 0
            Shortcut { sequences: ["Ctrl+Return", "Ctrl+Enter"]; enabled: root.draft.count > 0; onActivated: root.draft.create() }
            PanelHeader {
                title: "Paste text"; detail: root.draft.count > 0 ? root.draft.count + (root.draft.count === 1 ? " slide" : " slides") : ""
                IconButton { symbol: "folder"; label: "Take the text from a file"; onClicked: root.draft.load() }
            }
            RowLayout {
                spacing: 0
                Layout.fillWidth: true; Layout.fillHeight: true
                ColumnLayout {
                    Layout.preferredWidth: 340 - 2 * DS.space.l; Layout.maximumWidth: 340 - 2 * DS.space.l; Layout.fillHeight: true
                    Layout.leftMargin: DS.space.l; Layout.rightMargin: DS.space.l; Layout.bottomMargin: DS.space.l
                    spacing: DS.space.m
                    TextBox { Layout.fillWidth: true; text: root.draft.title; placeholderText: root.draft.text === "" ? "Title" : root.draft.name; Accessible.name: "Title"; onTextEdited: root.draft.title = text }
                    Editor { hint: "Song or other text"; text: root.draft.text; onTyped: t => root.draft.text = t }
                    Editor { visible: root.o.twoLanguages && root.o.pairing === "separate"; hint: "Second language"; text: root.draft.second; onTyped: t => root.draft.second = t }
                    LyricChoices {}
                }
                Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: DS.line }
                Item {
                    Layout.fillWidth: true; Layout.fillHeight: true
                    EmptyState { anchors.fill: parent; visible: root.draft.count === 0; symbol: "text.badge.plus"; title: "Slides appear here"; hint: "A blank line starts a new slide. A line like “Chorus” or “Verse 2” starts a group." }
                    SlideGrid { anchors.fill: parent; visible: root.draft.count > 0; model: root.draft.slides }
                }
            }
            Footer {
                LibraryMenu {}
                Item { Layout.fillWidth: true }
                DSButton { text: "Create"; kind: "primary"; key: Interchange.keys("Ctrl+Return"); enabled: root.draft.count > 0; onClicked: root.draft.create() }
            }
        }
    }
}
