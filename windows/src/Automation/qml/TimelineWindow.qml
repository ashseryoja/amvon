import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window
import Amvon.Core
import Amvon.Design
import Amvon.Automation

/// The timeline of a presentation: what it plays with, its transport, the strip over time and the list of cues.
Item {
    id: root
    readonly property real smallestWidth: 720
    readonly property real smallestHeight: 440
    /// Whoever types gives up the field first; the list would hand the keys back to it otherwise.
    function settle() { const f = root.Window.activeFocusItem; if (f) f.focus = false; cues.take() }
    Component.onCompleted: settle()
    TimelinePage { id: page }
    WindowUndo { undo: page.undo }
    WindowKeys { keys: ["Ctrl+Left"]; onPressed: page.seek(0) }
    Keys.onSpacePressed: page.toggle()
    EmptyState {
        id: nothing
        anchors.fill: parent; visible: !page.hasTimeline
        symbol: "timeline.selection"; title: "Choose a presentation"; hint: "Its timeline runs slides and actions in time with sound."
        DSButton { id: first; text: "Choose…"; kind: "primary"; onClicked: picking.openAt(first) }
    }
    ColumnLayout {
        visible: page.hasTimeline
        anchors.fill: parent; spacing: 0
        RowLayout {
            Layout.margins: DS.space.l; Layout.bottomMargin: 0; spacing: DS.space.m
            MenuButton { id: whose; look: "pill"; label: "Choose whose timeline to open"; symbol: "rectangle.on.rectangle"; text: page.name; onOpening: picking.openAt(whose) }
            DSButton { visible: page.other !== ""; text: "Use “" + page.other + "”"; tip: "Open the timeline of the presentation in the main window"; onClicked: page.openOther() }
            Item { Layout.fillWidth: true }
            MenuButton {
                look: "pill"; label: "Sound that plays with this timeline"; symbol: "waveform"; text: page.audioName || "Add sound"
                entries: () => page.sounds().map(l => ({ title: l.name, symbol: "music.note.list", enabled: l.items.length > 0, items: l.items.map(i => ({ id: i.id, title: i.name })) })).concat([{ line: true }, { id: "file", title: "Choose a file…", symbol: "folder" }, { id: "none", title: "Remove sound", symbol: "trash", enabled: page.audioName !== "" }])
                onChosen: id => { if (id === "file") App.choose({ title: "Choose the sound for this timeline", kinds: ["audio"] }, urls => page.useFile(urls[0])); else if (id === "none") page.removeSound(); else page.useSound(id) }
            }
        }
        RowLayout {
            Layout.margins: DS.space.l; spacing: DS.space.m
            IconButton { symbol: "backward.end.fill"; label: "Back to the beginning"; key: Fonts.main + "←"; onClicked: page.seek(0) }
            DSButton { implicitWidth: 52; symbol: page.isPlaying ? "pause.fill" : "play.fill"; kind: "primary"; tip: page.isPlaying ? "Pause" : "Play"; key: "Space"; Accessible.name: tip; enabled: page.canPlay; onClicked: page.toggle() }
            IconButton { symbol: "repeat"; label: "Start again at the end"; active: page.loops; onClicked: page.toggleLoop() }
            DSButton { text: page.isRecording ? "Recording" : "Record"; symbol: page.isRecording ? "record.circle.fill" : "record.circle"; kind: "outline"; tip: "Everything you run lands on the timeline at the current time"; Accessible.checked: page.isRecording; onClicked: page.toggleRecording(); Rectangle { anchors.fill: parent; z: -1; radius: height / 2; color: page.isRecording ? DS.selected : "transparent" } }
            RowLayout {
                Layout.leftMargin: DS.space.m; spacing: DS.space.s
                Text { id: clock; Layout.preferredWidth: Math.max(implicitWidth, digits.width); text: page.positionText; font: DS.digits(22); color: DS.ink; Accessible.name: "Position " + text; TextMetrics { id: digits; font: clock.font; text: "0:00.00" } }
                Text { Layout.alignment: Qt.AlignBaseline; text: "of " + page.endText; font: DS.small; color: DS.ink3 }
            }
            Item { Layout.fillWidth: true }
            Toggle { id: follow; text: "Follow timecode"; checked: page.follows; onToggled: page.follows = checked; Tip { text: "Moves with the timecode Amvon receives"; shown: follow.hovered } }
            ValueBox {
                visible: page.follows
                implicitWidth: 108; horizontalAlignment: TextInput.AlignHCenter
                label: "Timecode at the beginning"; tip: "Timecode at which this timeline begins"
                value: page.start; read: s => page.timecode(s); onTaken: t => page.setStart(t)
            }
        }
        Hairline { Layout.fillWidth: true }
        TimelineStrip { owner: page; onUsed: root.settle(); Layout.fillWidth: true; Layout.preferredHeight: implicitHeight; Layout.maximumHeight: implicitHeight }
        Hairline { Layout.fillWidth: true }
        CueList { id: cues; owner: page; Layout.fillWidth: true; Layout.fillHeight: true }
    }
    PresentationPicker { id: picking; owner: page }
}
