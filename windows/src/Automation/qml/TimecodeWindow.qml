import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.Automation

/// Timecode that comes in, and the timelines that follow it.
Item {
    id: root
    readonly property real smallestWidth: 600
    readonly property real smallestHeight: 440
    focus: true
    Component.onCompleted: forceActiveFocus()
    Keys.onSpacePressed: page.toggle()
    TimecodePage { id: page }
    ColumnLayout {
        anchors.fill: parent; spacing: 0
        ColumnLayout {
            Layout.fillWidth: true; Layout.topMargin: 36; Layout.bottomMargin: 36; spacing: DS.space.l
            Text { Layout.alignment: Qt.AlignHCenter; Layout.fillWidth: true; Layout.leftMargin: DS.space.xl; Layout.rightMargin: DS.space.xl; horizontalAlignment: Text.AlignHCenter; text: page.time || "00:00:00:00"; font: DS.digits(76); fontSizeMode: Text.HorizontalFit; minimumPixelSize: 30; color: page.isLocked ? DS.ink : DS.ink4; Accessible.name: "Timecode"; Accessible.description: page.time || "None" }
            StateLine { Layout.fillWidth: false; Layout.alignment: Qt.AlignHCenter; words: page.state }
            DSButton { Layout.alignment: Qt.AlignHCenter; text: page.isOn ? "Stop reading" : "Start reading"; kind: page.isOn ? "outline" : "primary"; key: "Space"; tip: text; onClicked: page.toggle() }
            Rectangle {
                visible: page.source === "file" && page.isOn
                Layout.alignment: Qt.AlignHCenter; implicitWidth: 320; implicitHeight: 3; radius: 1.5; color: DS.line2
                Accessible.role: Accessible.ProgressBar; Accessible.name: "Position in the file"; Accessible.description: Math.round(page.progress * 100) + "%"
                Rectangle { height: 3; radius: 1.5; width: 320 * page.progress; color: "#ffffff" }
            }
        }
        Hairline { Layout.fillWidth: true }
        ScrollColumn {
            Layout.fillWidth: true; Layout.fillHeight: true
            RowLayout {
                spacing: DS.space.xxl
                Block {
                    title: "Source"
                    Layout.preferredWidth: 1; Layout.alignment: Qt.AlignTop
                    Field { title: "Read from"; Choice { label: "Read from"; items: [{ value: "file", title: "Audio file" }, { value: "input", title: "Audio input" }, { value: "midi", title: "MIDI timecode" }]; value: page.source; onPicked: v => page.source = v } }
                    Field { visible: page.source === "file"; title: "File"; DSButton { Layout.maximumWidth: 260; text: page.file.length > 32 ? page.file.slice(0, 15) + "…" + page.file.slice(-15) : page.file || "Choose…"; kind: "outline"; tip: "Choose a sound file with recorded timecode"; onClicked: choosing.open() } }
                    Field { visible: page.source === "input"; title: "Input"; Choice { label: "Input"; items: page.devices; value: page.device; onPicked: v => page.device = v } }
                    Field { visible: page.source !== "midi"; title: "Channel"; Choice { label: "Channel"; items: [{ value: 0, title: "Left (1)" }, { value: 1, title: "Right (2)" }].concat([3, 4, 5, 6, 7, 8].map(n => ({ value: n - 1, title: String(n) }))); value: page.channel; onPicked: v => page.channel = v } }
                    Hint { visible: page.source === "input"; text: Qt.platform.os === "osx" ? "macOS asks for permission when you start reading." : "If nothing arrives, allow desktop apps to use the microphone in the privacy settings of Windows." }
                    Hint { visible: page.source === "midi" && page.midiIsOn; text: "Reads any MIDI device that sends timecode." }
                    Field { visible: page.source === "midi" && !page.midiIsOn; title: "MIDI is off"; DSButton { text: "Turn on MIDI"; kind: "outline"; onClicked: page.turnOnMidi() } }
                    Field { visible: page.source !== "midi"; title: "Frames per second"; Choice { label: "Frames per second"; items: page.rates; value: page.rate; onPicked: v => page.rate = v } }
                }
                Block {
                    title: "Timelines"
                    Layout.preferredWidth: 1; Layout.alignment: Qt.AlignTop
                    Toggle { Layout.fillWidth: true; text: "Follow incoming timecode"; checked: page.isFollowed; onToggled: page.isFollowed = checked }
                    Hint { visible: list.count === 0; text: "None yet. Turn on “Follow timecode” in a timeline." }
                    Repeater {
                        id: list
                        model: page.timelines
                        RowLayout {
                            id: line
                            required property string name
                            required property string range
                            required property bool isPlaying
                            Layout.minimumHeight: DS.height.row; spacing: DS.space.m
                            Symbol { Layout.preferredWidth: 16; name: line.isPlaying ? "play.fill" : "clock"; size: 14; color: line.isPlaying ? DS.ink : DS.ink3; Accessible.role: Accessible.StaticText; Accessible.name: line.isPlaying ? "Playing" : "Waiting" }
                            Text { Layout.fillWidth: true; text: line.name; font: DS.body; color: DS.ink; elide: Text.ElideRight }
                            Text { text: line.range; font: DS.small; color: DS.ink3 }
                        }
                    }
                    DSButton { Layout.topMargin: DS.space.xs; text: "Open timeline"; kind: "outline"; onClicked: App.ui.openWindow("timeline") }
                }
            }
        }
    }
    FileDialog { id: choosing; title: "Choose a sound file with recorded timecode"; nameFilters: ["Sound (*.wav *.aif *.aiff *.mp3 *.m4a *.aac *.flac *.ogg *.wma)", "All files (*)"]; onAccepted: page.choose(selectedFile) }
}
