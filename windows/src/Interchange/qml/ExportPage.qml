import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Interchange

/// Presentations or a playlist go out in a format of their own or of other programs.
Item {
    id: root
    readonly property var exports: Pages.exports
    readonly property var o: Interchange.options.export
    readonly property var format: exports.formats.find(f => f.id === o.format) || exports.formats[0]
    Component.onCompleted: exports.appear()
    Working { page: "export"; content: page }
    Component {
        id: page
        ColumnLayout {
            spacing: 0
            DefaultKey { enabled: root.exports.ready; onActivated: root.exports.start() }
            PanelHeader {
                title: "Export"; detail: root.exports.usesPlaylist || root.exports.chosen === 0 ? "" : Interchange.counted(root.exports.chosen) + " chosen"
                Segments { items: [{ value: false, title: "Presentations" }, { value: true, title: "Playlist" }]; value: root.exports.usesPlaylist; onPicked: v => root.exports.usesPlaylist = v }
            }
            RowLayout {
                spacing: 0
                Layout.fillWidth: true; Layout.fillHeight: true
                Loader { Layout.fillWidth: true; Layout.fillHeight: true; sourceComponent: root.exports.usesPlaylist ? playlists : songs }
                Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: DS.line }
                ScrollColumn {
                    Layout.preferredWidth: 320; Layout.fillHeight: true
                    inset: DS.space.l; spacing: DS.space.xl
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 2
                        SectionLabel { text: "Format"; Layout.bottomMargin: DS.space.xs }
                        Repeater {
                            model: root.exports.formats
                            ListRow {
                                id: row
                                required property var modelData
                                selected: root.format.id === modelData.id
                                focusPolicy: Qt.TabFocus
                                Accessible.role: Accessible.RadioButton; Accessible.name: modelData.title; Accessible.checked: selected
                                onClicked: Interchange.set("export.format", modelData.id)
                                Symbol { Layout.preferredWidth: 18; name: row.modelData.symbol; size: 14; color: DS.ink3 }
                                Text { Layout.fillWidth: true; text: row.modelData.title; font: DS.body; color: row.inkColor; elide: Text.ElideRight }
                                Symbol { visible: row.selected; name: "checkmark"; size: 13; color: DS.ink }
                            }
                        }
                    }
                    ColumnLayout {
                        id: options
                        readonly property string f: root.format.id
                        visible: f === "pdf" || f === "png" || f === "text"
                        Layout.fillWidth: true; spacing: DS.space.s
                        SectionLabel { text: "Options" }
                        Field {
                            visible: options.f === "pdf"; title: "Slides per page"
                            DropMenu { text: String(root.o.perPage); tip: "Slides per page"; menu: DSMenu { Repeater { model: [1, 3, 6, 9, 12]; DSMenuItem { required property int modelData; text: String(modelData); checkable: true; checked: modelData === root.o.perPage; onTriggered: Interchange.set("export.perPage", modelData) } } } }
                        }
                        Field { visible: options.f === "png" || options.f === "pdf" && root.o.perPage === 1; title: "Width"; Segments { items: [1280, 1920, 3840].map(w => ({ value: w, title: String(w) })); value: root.o.width; onPicked: v => Interchange.set("export.width", v) } }
                        component Switch: Toggle { property string name; Layout.fillWidth: true; Layout.preferredHeight: 20; checked: root.o[name]; onToggled: Interchange.set("export." + name, checked) }
                        Switch { visible: options.f === "text" || options.f === "pdf" && root.o.perPage > 1; text: "Group names"; name: "groupNames" }
                        Switch { visible: options.f !== "text"; text: "Style of the main screen"; name: "usesLook"; Tip { text: "As the main screen shows them in the current look, instead of their own style"; shown: parent.hovered } }
                        Switch { visible: options.f !== "text"; text: "Background pictures"; name: "includesMedia" }
                        Switch { visible: options.f === "png"; text: "Transparent background"; name: "transparent" }
                        Switch { text: "Leave out disabled slides"; name: "skipsDisabled" }
                    }
                }
            }
            Footer {
                Text { Layout.fillWidth: true; text: root.format.help; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight }
                DSButton { text: "Export…"; kind: "primary"; enabled: root.exports.ready; onClicked: root.exports.start() }
            }
        }
    }
    Component {
        id: songs
        ColumnLayout {
            spacing: 0
            TextBox { Layout.fillWidth: true; Layout.margins: DS.space.m; text: root.exports.search; placeholderText: "Search"; Accessible.name: placeholderText; onTextEdited: root.exports.search = text }
            EmptyState { visible: root.exports.songs.count === 0; Layout.fillWidth: true; Layout.fillHeight: true; symbol: "books.vertical"; title: root.exports.empty ? "No presentations yet" : "Nothing found"; hint: root.exports.empty ? "Import or create one first." : "Try another word." }
            ListView {
                id: list
                visible: root.exports.songs.count > 0; Layout.fillWidth: true; Layout.fillHeight: true
                leftMargin: DS.space.m; rightMargin: DS.space.m; bottomMargin: DS.space.m; spacing: 2; clip: true; boundsBehavior: Flickable.StopAtBounds
                model: root.exports.songs
                ScrollBar.vertical: SlimScrollBar {}
                WheelScroll { flickable: list }
                delegate: Loader {
                    id: cell
                    required property string key
                    required property string name
                    required property bool isLibrary
                    required property bool on
                    width: list.width - 2 * DS.space.m
                    sourceComponent: isLibrary ? library : song
                    Component { id: library; RowLayout { SectionLabel { Layout.leftMargin: DS.space.m; text: cell.name } DSButton { text: cell.on ? "None" : "All"; tip: cell.on ? "Choose none of this library" : "Choose the whole library"; onClicked: root.exports.toggleLibrary(cell.name) } } }
                    Component { id: song; CheckRow { title: cell.name; on: cell.on; onPicked: root.exports.toggle(cell.key) } }
                }
            }
        }
    }
    Component {
        id: playlists
        Item {
            EmptyState { anchors.fill: parent; visible: root.exports.playlists.length === 0; symbol: "list.bullet"; title: "No playlists yet"; hint: "Make one in the show view." }
            ListView {
                id: rows
                anchors.fill: parent
                leftMargin: DS.space.m; rightMargin: DS.space.m; topMargin: DS.space.m; bottomMargin: DS.space.m; spacing: 2; clip: true; boundsBehavior: Flickable.StopAtBounds
                model: root.exports.playlists
                ScrollBar.vertical: SlimScrollBar {}
                WheelScroll { flickable: rows }
                delegate: ListRow {
                    id: row
                    required property var modelData
                    width: rows.width - 2 * DS.space.m
                    selected: root.exports.playlist === modelData.id
                    focusPolicy: Qt.TabFocus
                    Accessible.role: Accessible.RadioButton; Accessible.name: modelData.name; Accessible.checked: selected
                    onClicked: root.exports.playlist = modelData.id
                    Text { Layout.fillWidth: true; text: row.modelData.name; font: DS.body; color: row.inkColor; elide: Text.ElideRight }
                    Text { text: row.modelData.count; font: DS.small; color: DS.ink3 }
                }
            }
        }
    }
}
