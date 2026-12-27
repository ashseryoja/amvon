import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Interchange

/// Settings: backups by themselves, and where new presentations go.
ColumnLayout {
    id: root
    readonly property var o: Interchange.options
    spacing: DS.space.xxl
    Component.onCompleted: Interchange.loadThemes()
    ColumnLayout {
        Layout.fillWidth: true; spacing: DS.space.m
        SectionLabel { text: "Automatic backups" }
        Field { title: "How often"; Segments { items: Pages.schedules; value: root.o.backupSchedule; onPicked: v => Interchange.set("backupSchedule", v) } }
        Field { visible: root.o.backupSchedule !== "off"; title: "Keep the last"; Counter { label: "Automatic backups to keep"; value: root.o.backupLimit; from: 1; to: 100; onPicked: v => Interchange.set("backupLimit", v) } }
        Toggle { Layout.fillWidth: true; Layout.preferredHeight: 20; text: "Include pictures, videos and sounds"; checked: root.o.backupIncludesMedia; onToggled: Interchange.set("backupIncludesMedia", checked) }
        Field {
            title: "Folder"
            DropMenu {
                text: Pages.folderTitle(root.o.backupFolder || ""); symbol: "folder"; tip: "Folder for backups"
                menu: DSMenu {
                    DSMenuItem { text: "Inside the workspace"; checkable: true; checked: !root.o.backupFolder; onTriggered: Interchange.set("backupFolder", null) }
                    DSMenuItem { text: "Choose folder…"; onTriggered: Pages.chooseBackupFolder() }
                }
            }
        }
        Text { Layout.fillWidth: true; text: "A backup is made only when something changed, and never while the audience output is on."; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap }
        DSButton { text: "Show backups"; kind: "outline"; onClicked: Pages.open("backups") }
    }
    ColumnLayout {
        Layout.fillWidth: true; spacing: DS.space.m
        SectionLabel { text: "New presentations" }
        Field { title: "Library"; LibraryMenu {} }
        Field { title: "Style of imported text"; ThemeMenu { path: "lyricTheme"; choice: root.o.lyricTheme } }
    }
}
