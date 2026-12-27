import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Interchange

/// A whole workspace of ProPresenter comes in: what is there, and what of it is wanted.
Item {
    id: root
    readonly property var source: Pages.source
    Component.onCompleted: source.find()
    Working { page: "propresenter"; content: root.source.ready ? list : none }
    Component {
        id: none
        EmptyState {
            symbol: "tray"; title: "No ProPresenter workspace found"; hint: root.source.problem || "Choose its folder if it is on another disk. Amvon only reads it."
            DSButton { text: "Choose folder…"; kind: "primary"; onClicked: root.source.choose() }
        }
    }
    Component {
        id: list
        ColumnLayout {
            spacing: 0
            DefaultKey { enabled: go.enabled; onActivated: root.source.start() }
            PanelHeader {
                title: "From ProPresenter"
                DropMenu {
                    text: root.source.name; symbol: "folder"; tip: "Workspace of ProPresenter"
                    menu: DSMenu {
                        id: places
                        Instantiator {
                            model: root.source.sources
                            delegate: DSMenuItem { required property var modelData; text: modelData.name; checkable: true; checked: modelData.name === root.source.name; onTriggered: root.source.use(modelData.root) }
                            onObjectAdded: (i, o) => places.insertItem(i, o)
                            onObjectRemoved: (i, o) => places.removeItem(o)
                        }
                        DSMenuSeparator {}
                        DSMenuItem { text: "Choose folder…"; onTriggered: root.source.choose() }
                    }
                }
            }
            ScrollColumn {
                Layout.fillWidth: true; Layout.fillHeight: true
                spacing: DS.space.xxl
                ColumnLayout {
                    Layout.fillWidth: true; spacing: DS.space.s
                    SectionLabel { text: "Libraries" }
                    TwoColumns {
                        Repeater {
                            model: root.source.libraries
                            CheckRow { required property var modelData; title: modelData.name; detail: modelData.count; symbol: "books.vertical"; on: root.source.chosenLibraries.indexOf(modelData.name) >= 0; onPicked: root.source.toggleLibrary(modelData.name) }
                        }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true; spacing: DS.space.s
                    SectionLabel { text: "Everything else" }
                    TwoColumns {
                        Repeater {
                            model: root.source.parts
                            CheckRow { required property var modelData; title: modelData.title; detail: modelData.count; symbol: modelData.symbol; on: root.source.chosenParts.indexOf(modelData.id) >= 0; onPicked: root.source.togglePart(modelData.id) }
                        }
                    }
                    Text { visible: text !== ""; Layout.fillWidth: true; Layout.leftMargin: DS.space.m; text: root.source.nothing; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap }
                }
                ColumnLayout {
                    Layout.fillWidth: true; spacing: DS.space.m
                    SectionLabel { text: "How" }
                    Field { title: "If it is already in Amvon"; Segments { items: Pages.policies; value: root.source.policy; onPicked: v => root.source.policy = v } }
                    Text { Layout.fillWidth: true; text: root.source.policyHelp; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap }
                    component Switch: Toggle { visible: text !== ""; Layout.fillWidth: true; Layout.preferredHeight: 18 }
                    Switch { text: root.source.media; checked: root.source.copiesMedia; onToggled: root.source.copiesMedia = checked }
                    Switch { text: root.source.hasLooks ? "Switch to the look in use there" : ""; checked: root.source.usesLiveLook; onToggled: root.source.usesLiveLook = checked }
                    Switch { text: root.source.macros; checked: root.source.createsMacros; onToggled: root.source.createsMacros = checked }
                }
            }
            Footer {
                Text { Layout.fillWidth: true; text: root.source.note; font: DS.small; color: DS.ink3; elide: Text.ElideRight }
                DSButton { id: go; text: "Import"; kind: "primary"; enabled: root.source.chosenParts.length > 0; onClicked: root.source.start() }
            }
        }
    }
}
