import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

ColumnLayout {
    id: root
    readonly property var set: Media.settings
    readonly property var space: { set.recordFolder; set.recordHeight; set.recordRate; set.recordCodec; set.recordMegabits; set.recordSound; set.recordKilobits; set.recordScreen; return Media.recordSpace() }
    spacing: DS.space.s
    enabled: Media.recorder.phase === "idle"
    opacity: enabled ? 1 : 0.5
    Component.onCompleted: Media.findCodecs()
    SectionLabel { text: "Picture" }
    Field { title: "Screen"; Choice { look: "pill"; label: "Screen"; items: Media.screens; value: root.set.recordScreen; onPicked: v => root.set.recordScreen = v } }
    Field { title: "Size"; Choice { look: "pill"; label: "Size"; items: [{ value: 0, title: "Same as the screen" }, { value: 2160, title: "2160 lines" }, { value: 1440, title: "1440 lines" }, { value: 1080, title: "1080 lines" }, { value: 720, title: "720 lines" }, { value: 540, title: "540 lines" }]; value: root.set.recordHeight; onPicked: v => root.set.recordHeight = v } }
    Field { title: "Frames per second"; Choice { look: "pill"; label: "Frames per second"; items: [24, 25, 30, 50, 60]; value: root.set.recordRate; onPicked: v => root.set.recordRate = v } }
    Field { title: "Format"; Choice { look: "pill"; label: "Format"; items: Media.codecs; value: root.set.recordCodec; onPicked: v => root.set.recordCodec = v } }
    Text { visible: text !== ""; Layout.fillWidth: true; text: Media.codecNote; font: DS.small; color: DS.warn; wrapMode: Text.Wrap }
    Field { title: "File"; Segments { items: [{ value: "mov", title: "MOV" }, { value: "mp4", title: "MP4" }]; value: root.set.recordContainer; onPicked: v => root.set.recordContainer = v } }
    Field {
        title: "Bit rate"
        Choice { look: "pill"; label: "Bit rate"; items: [{ value: false, title: "Automatic" }, { value: true, title: "Own" }]; value: root.set.recordOwnRate; onPicked: v => root.set.recordOwnRate = v }
        NumberBox { small: true; visible: root.set.recordOwnRate; implicitWidth: 96; label: "Bit rate in megabits per second"; from: 0.5; to: 200; decimals: 1; unit: "Mbit/s"; value: root.set.recordMegabits; onChanged: v => root.set.recordMegabits = v }
    }
    SectionLabel { text: "Sound"; Layout.topMargin: DS.space.xl }
    Toggle { Layout.fillWidth: true; text: "Record media, audio and inputs"; checked: root.set.recordSound; onToggled: root.set.recordSound = checked }
    Field { visible: root.set.recordSound; title: "Sound quality"; Choice { look: "pill"; label: "Sound quality"; items: [128, 192, 256, 320].map(n => ({ value: n, title: n + " kbit/s" })); value: root.set.recordKilobits; onPicked: v => root.set.recordKilobits = v } }
    SectionLabel { text: "File"; Layout.topMargin: DS.space.xl }
    Field {
        title: "Folder"
        Text { Layout.maximumWidth: 340; text: root.set.recordFolder; font: DS.small; color: DS.ink3; elide: Text.ElideMiddle }
        DSButton { text: "Choose…"; kind: "outline"; onClicked: Media.chooseRecordFolder() }
    }
    Field { visible: root.space.text !== undefined; title: "Free space"; Text { text: root.space.text || ""; font: DS.body; color: root.space.isLow ? DS.warn : DS.ink3 } }
}
