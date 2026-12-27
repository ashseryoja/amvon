import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Interchange

/// Any files Amvon can read: chosen or dropped, then imported together.
Item {
    id: root
    readonly property var files: Pages.files
    readonly property var o: Interchange.options
    Component.onCompleted: files.appear()
    Working { page: "files"; content: root.files.count === 0 ? none : list }
    DropArea {
        anchors.fill: parent; keys: ["text/uri-list"]
        onDropped: d => { root.files.drop(d.urls); d.accept() }
        Rectangle { anchors { fill: parent; margins: DS.space.m } visible: parent.containsDrag; radius: DS.radius.m; color: "transparent"; border.color: DS.line3; border.width: 2 }
    }
    Component {
        id: none
        EmptyState {
            symbol: "square.and.arrow.down.on.square"; title: "Drop files here"; hint: "Text, Word, PowerPoint, PDF, pictures, .pro presentations and Amvon bundles."
            DSButton { text: "Choose files…"; kind: "primary"; onClicked: root.files.choose() }
            DSButton { text: "Choose folder…"; kind: "outline"; onClicked: root.files.chooseFolder() }
        }
    }
    Component {
        id: list
        ColumnLayout {
            spacing: 0
            DefaultKey { onActivated: root.files.start() }
            PanelHeader {
                title: "Files"; detail: Interchange.counted(root.files.count)
                DSButton { text: "Clear"; onClicked: root.files.clear() }
                IconButton { symbol: "plus"; label: "Add files"; onClicked: root.files.choose() }
            }
            RowLayout {
                spacing: 0
                Layout.fillWidth: true; Layout.fillHeight: true
                ListView {
                    id: rows
                    Layout.fillWidth: true; Layout.fillHeight: true
                    leftMargin: DS.space.m; rightMargin: DS.space.m; topMargin: DS.space.m; bottomMargin: DS.space.m; spacing: 2; clip: true; boundsBehavior: Flickable.StopAtBounds; reuseItems: true
                    model: root.files.files
                    ScrollBar.vertical: SlimScrollBar {}
                    WheelScroll { flickable: rows }
                    delegate: ListRow {
                        id: row
                        required property string key
                        required property string name
                        required property string path
                        required property string title
                        required property string symbol
                        required property bool unusable
                        width: rows.width - 2 * DS.space.m
                        Accessible.role: Accessible.ListItem; Accessible.name: name + ", " + title
                        Symbol { Layout.preferredWidth: 18; name: row.symbol; size: 14; color: DS.ink3 }
                        Text { Layout.fillWidth: true; text: row.name; font: DS.body; color: row.inkColor; elide: Text.ElideMiddle }
                        Text { text: row.title; font: DS.small; color: row.unusable ? DS.warn : DS.ink3 }
                        IconButton { symbol: "xmark"; label: "Remove from the list"; size: 24; onClicked: root.files.remove(row.key) }
                        Tip { parent: row; text: row.path; shown: row.hovered }
                    }
                }
                Rectangle { visible: root.files.hasOptions; Layout.fillHeight: true; implicitWidth: 1; color: DS.line }
                ScrollColumn {
                    visible: root.files.hasOptions; Layout.preferredWidth: 340; Layout.fillHeight: true
                    inset: DS.space.l; spacing: DS.space.xl
                    component Group: ColumnLayout { Layout.fillWidth: true; spacing: DS.space.s }
                    Group { visible: root.files.hasText; SectionLabel { text: "Text" } LyricChoices { twoTexts: false } }
                    Group {
                        visible: root.files.hasPowerPoint
                        readonly property var way: Pages.slideModes.find(m => m.value === root.o.powerPoint) || Pages.slideModes[0]
                        SectionLabel { text: "PowerPoint" }
                        Segments { items: Pages.slideModes; value: root.o.powerPoint; onPicked: v => Interchange.set("powerPoint", v) }
                        Text { Layout.fillWidth: true; text: parent.way.help; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap }
                        Field { visible: root.o.powerPoint === "text" && !root.files.hasText; title: "Style"; ThemeMenu { path: "lyricTheme"; choice: root.o.lyricTheme } }
                    }
                    Group { visible: root.files.hasPictures; SectionLabel { text: "Pictures" } Field { title: "On the slide"; Segments { items: [{ value: false, title: "Whole" }, { value: true, title: "Fill" }]; value: root.o.fillsPictures; onPicked: v => Interchange.set("fillsPictures", v) } } }
                    Group { visible: root.files.hasReady; SectionLabel { text: "If it is already in Amvon" } Segments { items: Pages.policies.map(p => ({ value: p.id, title: p.title })); value: root.o.filePolicy; onPicked: v => Interchange.set("filePolicy", v) } }
                }
            }
            Footer {
                LibraryMenu {}
                Item { Layout.fillWidth: true }
                DSButton { text: "Import"; kind: "primary"; onClicked: root.files.start() }
            }
        }
    }
}
