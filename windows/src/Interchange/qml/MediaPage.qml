import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Interchange

/// Files that presentations, playlists and props use but cannot find.
Item {
    id: root
    readonly property var media: Pages.media
    Component.onCompleted: media.appear()
    Working { page: "media"; content: root.media.scanned ? list : none }
    Component {
        id: none
        EmptyState {
            symbol: "photo.badge.exclamationmark"; title: "Look for missing media"; hint: "Amvon goes through every presentation, playlist and prop."
            DSButton { text: "Look"; kind: "primary"; onClicked: root.media.scanNow() }
        }
    }
    Component {
        id: list
        ColumnLayout {
            spacing: 0
            DefaultKey { enabled: root.media.chosen > 0; onActivated: root.media.relink() }
            PanelHeader {
                title: "Missing media"; detail: root.media.count > 0 ? Interchange.counted(root.media.count) + " of " + Interchange.counted(root.media.total) : ""
                DSButton { visible: root.media.count > 0; text: "Search in a folder…"; kind: root.media.chosen > 0 ? "outline" : "primary"; onClicked: root.media.search() }
                MoreMenu {
                    menu: DSMenu {
                        DSMenuItem { text: "Look again"; onTriggered: root.media.scanNow() }
                        DSMenuItem { text: "Gather all media into the workspace"; enabled: root.media.outside > 0; onTriggered: root.media.gather() }
                    }
                }
            }
            EmptyState {
                visible: root.media.count === 0; Layout.fillWidth: true; Layout.fillHeight: true
                symbol: "checkmark.circle"; title: "All media is here"; hint: root.media.summary
                DSButton { visible: root.media.outside > 0; text: "Gather into the workspace"; kind: "outline"; tip: "Copies " + root.media.outsideSize + " into the media folder of Amvon"; onClicked: root.media.gather() }
            }
            ListView {
                id: rows
                visible: root.media.count > 0; Layout.fillWidth: true; Layout.fillHeight: true
                leftMargin: DS.space.m; rightMargin: DS.space.m; topMargin: DS.space.m; bottomMargin: DS.space.m; spacing: 2; clip: true; boundsBehavior: Flickable.StopAtBounds
                model: root.media.missing
                ScrollBar.vertical: SlimScrollBar {}
                WheelScroll { flickable: rows }
                delegate: ListRow {
                    id: row
                    required property string key
                    required property string name
                    required property string path
                    required property string use
                    required property string uses
                    required property string symbol
                    required property string chosen
                    required property string label
                    required property var matches
                    width: rows.width - 2 * DS.space.m; height: 48
                    Accessible.role: Accessible.ListItem; Accessible.name: name + ", " + use + ", " + label
                    FilePicture { path: row.chosen; symbol: row.symbol; Layout.rightMargin: DS.space.l - DS.space.m }
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 2
                        Text { id: title; Layout.fillWidth: true; text: row.name; font: DS.body; color: row.inkColor; elide: Text.ElideMiddle; HoverHandler { id: overName } Tip { text: row.path; shown: overName.hovered } }
                        Text { Layout.fillWidth: true; text: row.use; font: DS.small; color: DS.ink3; elide: Text.ElideRight; HoverHandler { id: overUse } Tip { text: row.uses; shown: overUse.hovered } }
                    }
                    DropMenu {
                        text: row.label; symbol: row.chosen ? "link" : ""; tip: row.chosen || "Choose what to link"
                        menu: DSMenu {
                            id: found
                            Instantiator {
                                model: row.matches
                                delegate: DSMenuItem { required property var modelData; text: modelData.title; checkable: true; checked: modelData.path === row.chosen; onTriggered: root.media.choose(row.key, modelData.path) }
                                onObjectAdded: (i, o) => found.insertItem(i, o)
                                onObjectRemoved: (i, o) => found.removeItem(o)
                            }
                            DSMenuSeparator { visible: row.matches.length > 0; height: visible ? implicitHeight : 0 }
                            DSMenuItem { text: "Choose file…"; onTriggered: root.media.pick(row.key) }
                            DSMenuItem { visible: row.chosen !== ""; height: visible ? implicitHeight : 0; text: "Leave as it is"; onTriggered: root.media.choose(row.key, "") }
                        }
                    }
                }
            }
            Footer {
                visible: root.media.count > 0
                Text { Layout.fillWidth: true; text: root.media.note; font: DS.small; color: DS.ink3; elide: Text.ElideRight }
                DSButton { visible: root.media.chosen > 0; text: "Relink " + root.media.chosen; kind: "primary"; onClicked: root.media.relink() }
            }
        }
    }
}
