import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

ColumnLayout {
    id: root
    readonly property var set: Media.settings
    spacing: DS.space.s
    SectionLabel { text: "Added files" }
    Toggle { Layout.fillWidth: true; text: "Copy added files into the workspace"; checked: root.set.copiesMedia; onToggled: root.set.copiesMedia = checked; Tip { text: "Off: files play from where they are, and nothing is copied. On: added files are copied into the workspace\nand keep working when the original is moved or a drive is unplugged."; shown: parent.hovered } }
    Field { title: "Scaling"; Choice { look: "pill"; label: "Scaling"; items: Media.scalings; value: root.set.importScaling; onPicked: v => root.set.importScaling = v } }
    Field { title: "Videos at the end"; Choice { look: "pill"; label: "Videos at the end"; items: Media.modes; value: root.set.importPlayback; onPicked: v => root.set.importPlayback = v } }
    Field { title: "Shown"; Segments { items: [{ value: false, title: "Behind words" }, { value: true, title: "Instead of words" }]; value: root.set.importForeground; onPicked: v => root.set.importForeground = v } }
}
