import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.MediaAudio

/// One picture, video, track or input: where it starts and ends, how it plays and what it looks like.
Item {
    id: root
    readonly property real preferredWidth: 940
    readonly property real preferredHeight: 660
    readonly property var now: Media.inspector
    readonly property var f: now.fields
    readonly property bool isInput: now.kind === "input"
    readonly property bool isSound: now.kind === "audio"
    readonly property bool isStill: now.kind === "image"
    readonly property bool plays: now.kind === "video" || isSound
    MediaMenu { id: menu }
    Component.onCompleted: now.open(picture)
    Component.onDestruction: now.close()

    EmptyState { visible: root.now.kind === ""; anchors.fill: parent; symbol: "slider.horizontal.3"; title: "Nothing chosen"; hint: "Right-click an item in the media or audio bin and choose Edit." }
    RowLayout {
        visible: root.now.kind !== ""
        anchors.fill: parent
        spacing: 0
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumWidth: 380; Layout.margins: DS.space.xl
            spacing: DS.space.l
            RowLayout {
                TextField { id: name; Layout.fillWidth: true; font: DS.display(15); color: DS.ink; padding: 0; background: null; selectByMouse: true; selectionColor: "#ffffff"; selectedTextColor: "#000000"; Accessible.name: "Name"; onEditingFinished: { root.f.name = text; text = root.f.name } ContextMenu.menu: TextMenu { field: name } Binding { target: name; property: "text"; value: root.f.name; when: !name.activeFocus; restoreMode: Binding.RestoreNone } }
                IconButton { visible: !root.isInput && !root.now.isMissing; symbol: "folder"; label: Media.revealTitle + ": " + root.now.file.split(/[\\/]/).pop(); onClicked: root.now.reveal() }
            }
            RowLayout {
                visible: root.now.isMissing
                spacing: DS.space.l
                ColumnLayout {
                    Layout.fillWidth: true; spacing: DS.space.s
                    Row { spacing: DS.space.s; Symbol { name: "questionmark.folder"; size: 15; color: DS.bad } Text { text: "The file is missing."; font: DS.small; color: DS.bad } }
                    TextEdit { Layout.fillWidth: true; readOnly: true; selectByMouse: true; wrapMode: TextEdit.WrapAnywhere; text: "It was at " + root.now.file; font: DS.small; color: DS.ink3; selectionColor: "#ffffff"; selectedTextColor: "#000000" }
                }
                DSButton { text: "Locate…"; kind: "outline"; onClicked: root.now.locate() }
            }
            Item {
                visible: !root.isSound && !root.now.isMissing
                Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumHeight: 120; Layout.preferredHeight: width * 9 / 16; Layout.maximumHeight: Math.max(120, width * 9 / 16)
                Item {
                    id: frame
                    anchors { horizontalCenter: parent.horizontalCenter; top: parent.top }
                    width: Math.min(parent.width, parent.height * 16 / 9); height: width * 9 / 16
                    Rectangle { anchors.fill: parent; radius: DS.radius.m; color: DS.bg }
                    RoundFeed { id: picture; anchors.fill: parent }
                    Rectangle { anchors.fill: parent; radius: DS.radius.m; color: "transparent"; border.color: DS.line }
                    Text { visible: text !== ""; anchors.centerIn: parent; width: parent.width - 32; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; text: root.now.problem; font: DS.small; color: DS.ink3 }
                    DSButton { visible: root.isInput && !picture.isShown; anchors.centerIn: parent; text: "Show picture"; kind: "outline"; tip: "Turns this input on for the preview only"; onClicked: root.now.openInput() }
                }
            }
            ColumnLayout {
                visible: root.plays && !root.now.isMissing
                Layout.fillWidth: true
                spacing: DS.space.m
                Scrubber { Layout.fillWidth: true; implicitHeight: 26; label: "Preview position"; position: root.now.position; length: root.now.length; from: root.f.inPoint; to: root.f.outPoint; markers: marks.times; names: marks.names; onSeek: t => root.now.seek(t) }
                RowLayout {
                    spacing: DS.space.s
                    TimeField { label: "Start"; value: root.f.inPoint; onChanged: v => root.f.inPoint = v }
                    IconButton { symbol: "arrow.right.to.line.compact"; label: "Start here"; onClicked: root.now.startHere() }
                    Item { Layout.fillWidth: true }
                    IconButton { visible: root.now.kind === "video"; size: 34; symbol: root.now.isPlaying ? "pause.fill" : "play.fill"; label: root.now.isPlaying ? "Pause the preview" : "Play the preview without sound"; onClicked: root.now.toggle() }
                    Text { Layout.preferredWidth: 60; horizontalAlignment: Text.AlignHCenter; text: Media.exact(root.now.position); font: Qt.font({ family: DS.small.family, pixelSize: DS.small.pixelSize, features: { "tnum": 1 } }); color: DS.ink3 }
                    Item { Layout.fillWidth: true }
                    IconButton { symbol: "arrow.left.to.line.compact"; label: "End here"; onClicked: root.now.endHere() }
                    TimeField { label: "End"; value: root.f.outPoint; onChanged: v => root.f.outPoint = v }
                }
            }
            Hairline { visible: root.plays && !root.now.isMissing }
            ColumnLayout {
                visible: root.plays && !root.now.isMissing
                Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumHeight: 92
                spacing: DS.space.s
                RowLayout {
                    SectionLabel { text: "Markers"; Layout.fillWidth: true }
                    IconButton { symbol: "plus"; label: "Add a marker at " + Media.exact(root.now.position); size: 28; onClicked: root.now.addMarker() }
                }
                Text { visible: marks.count === 0; Layout.fillWidth: true; text: "A marker names a moment and can run a command when it is reached."; font: DS.small; color: DS.ink4; wrapMode: Text.Wrap }
                ListView {
                    id: marks
                    property var times: []
                    property var names: []
                    function read() { const t = [], n = []; for (let i = 0; i < count; ++i) { const k = root.now.markers.keyAt(i); t.push(root.now.markers.value(k, "time")); n.push(root.now.markers.value(k, "name")) } times = t; names = n }
                    Connections { target: root.now; function onItemChanged() { marks.read() } }
                    Component.onCompleted: read()
                    Layout.fillWidth: true; Layout.fillHeight: true
                    clip: true; model: root.now.markers; spacing: DS.space.s; acceptedButtons: Qt.NoButton; boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: SlimScrollBar {}
                    WheelScroll { flickable: marks }
                    delegate: RowLayout {
                        id: mark
                        required property string key
                        required property real time
                        required property string name
                        required property string command
                        required property bool hasCommand
                        width: marks.width; height: DS.height.control
                        spacing: DS.space.s
                        TimeField { label: "Marker time"; value: mark.time; onChanged: v => root.now.setMarkerTime(mark.key, v) }
                        TextBox { id: words; Layout.fillWidth: true; Layout.minimumWidth: 80; placeholderText: "Name"; Accessible.name: "Marker name"; onEditingFinished: if (text !== mark.name) root.now.setMarkerName(mark.key, text); Binding { target: words; property: "text"; value: mark.name; when: !words.activeFocus; restoreMode: Binding.RestoreNone } }
                        MenuPill { text: mark.command; label: "Command"; quiet: !mark.hasCommand; Layout.maximumWidth: 170; onClicked: menu.show("command", mark.key, this) }
                        IconButton { symbol: "trash"; label: "Delete marker"; size: 28; onClicked: root.now.removeMarker(mark.key) }
                    }
                }
            }
            Item { visible: !root.plays || root.now.isMissing; Layout.fillHeight: true }
        }
        Hairline { vertical: true }
        ScrollColumn {
            Layout.preferredWidth: 372; Layout.fillHeight: true
            spacing: DS.space.s
            // Picture
            SectionLabel { visible: !root.isSound; text: "Picture" }
            Field { visible: !root.isSound; title: "Scaling"; PillChoice { label: "Scaling"; items: Media.scalings; value: root.f.scaling; onPicked: v => root.f.scaling = v } }
            Field {
                visible: !root.isSound; title: "Flip"
                IconButton { symbol: "arrow.left.and.right.righttriangle.left.righttriangle.right"; label: "Flip left and right"; active: root.f.flipsAcross; onClicked: root.f.flipsAcross = !root.f.flipsAcross }
                IconButton { symbol: "arrow.up.and.down.righttriangle.up.righttriangle.down"; label: "Flip upside down"; active: root.f.flipsOver; onClicked: root.f.flipsOver = !root.f.flipsOver }
            }
            Field { visible: !root.isSound && !root.isInput; title: "Shown"; Segments { items: [{ value: false, title: "Behind words" }, { value: true, title: "Instead of words" }]; value: root.f.isForeground; onPicked: v => root.f.isForeground = v } }
            // Playback
            SectionLabel { visible: !root.isInput; text: "Playback"; Layout.topMargin: root.isSound ? 0 : DS.space.xl }
            Field { visible: !root.isInput; title: "At the end"; PillChoice { label: "At the end"; items: root.isStill ? [{ value: root.f.playback === "stop" ? "stop" : "loop", title: "Stay" }, Media.modes.find(m => m.value === "next")] : Media.modes; value: root.f.playback; onPicked: v => root.f.playback = v } }
            Field { visible: root.isStill && root.f.playback === "next"; title: "Seconds on screen"; Seconds { label: "Seconds on screen"; from: 0.5; to: 86400; value: root.f.stillDuration; onChanged: v => root.f.stillDuration = v } }
            ValueSlider { visible: root.plays && root.f.playback === "loop"; title: "Blend the loop"; to: 5; unit: "s"; decimals: 1; value: root.f.softLoop; onChanged: v => root.f.softLoop = v }
            Field { visible: root.plays && root.f.playback === "loop"; title: "Times"; PillChoice { label: "Times"; items: [{ value: 0, title: "Until cleared" }].concat([2, 3, 4, 5, 10].map(n => ({ value: n, title: n + " times" }))); value: root.f.loopCount; onPicked: v => root.f.loopCount = v } }
            Toggle { visible: root.now.kind === "video" && (root.f.playback !== "loop" || root.f.loopCount > 0); Layout.fillWidth: true; text: "Clear the screen at the end"; checked: root.f.clearsAtEnd; onToggled: root.f.clearsAtEnd = checked; Tip { text: "The picture or video that was on before comes back"; shown: parent.hovered } }
            ValueSlider { visible: root.plays; title: "Volume"; neutral: 1; unit: "%"; factor: 100; value: root.f.volume; onChanged: v => root.f.volume = v }
            FadeField { visible: !root.isInput; title: "Fade in"; own: root.f.hasFadeIn; value: root.f.fadeIn; onOwned: v => root.f.hasFadeIn = v; onChanged: v => root.f.fadeIn = v }
            FadeField { visible: !root.isInput; title: "Fade out"; own: root.f.hasFadeOut; value: root.f.fadeOut; onOwned: v => root.f.hasFadeOut = v; onChanged: v => root.f.fadeOut = v }
            // Sound of an input
            SectionLabel { visible: root.isInput; text: "Sound"; Layout.topMargin: DS.space.xl }
            Field { visible: root.isInput; title: "Audio input"; PillChoice { label: "Audio input"; items: root.now.microphones; value: root.f.audioDevice; onPicked: v => root.f.audioDevice = v } }
            ValueSlider { visible: root.isInput && root.f.audioDevice !== ""; title: "Volume"; neutral: 1; unit: "%"; factor: 100; value: root.f.volume; onChanged: v => root.f.volume = v }
            // Colour
            RowLayout {
                visible: !root.isSound
                Layout.fillWidth: true; Layout.topMargin: DS.space.xl
                spacing: DS.space.s
                SectionLabel { text: "Colour"; Layout.fillWidth: true }
                MenuPill { text: root.now.preset; label: "Colour presets"; onClicked: menu.show("presets", "", this) }
                IconButton { symbol: "arrow.counterclockwise"; label: "Reset colour"; size: 28; enabled: !root.now.isPlain; onClicked: root.now.resetColour() }
            }
            Effect { visible: !root.isSound; title: "Brightness"; name: "brightness"; from: -1 }
            Effect { visible: !root.isSound; title: "Contrast"; name: "contrast"; to: 2; neutral: 1; unit: "%" }
            Effect { visible: !root.isSound; title: "Saturation"; name: "saturation"; to: 2; neutral: 1; unit: "%" }
            Effect { visible: !root.isSound; title: "Hue"; name: "hue"; from: -180; to: 180; unit: "°"; factor: 1 }
            Effect { visible: !root.isSound; title: "Blur"; name: "blur"; unit: "%" }
            RowLayout {
                visible: !root.isSound
                spacing: DS.space.m
                Effect { title: "Tint"; name: "tintAmount"; unit: "%" }
                ColorWell { color: root.f.tint; withOpacity: false; label: "Tint colour"; onPicked: c => root.f.tint = c }
            }
            Effect { visible: !root.isSound; title: "Greyscale"; name: "monochrome"; unit: "%" }
            Effect { visible: !root.isSound; title: "Sepia"; name: "sepia"; unit: "%" }
            Effect { visible: !root.isSound; title: "Vignette"; name: "vignette"; unit: "%" }
        }
    }
    component Effect: ValueSlider { property string name; factor: 100; value: root.f[name]; onChanged: v => root.f[name] = v }
    component FadeField: Field {
        id: fade
        property bool own
        property real value
        signal owned(bool on)
        signal changed(real value)
        PillChoice { label: fade.title; items: [{ value: false, title: "General" }, { value: true, title: "Own" }]; value: fade.own; onPicked: v => fade.owned(v) }
        Seconds { visible: fade.own; implicitWidth: 48; label: fade.title; from: 0; to: 30; value: fade.value; onChanged: v => fade.changed(v) }
    }
}
