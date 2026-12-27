import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Window
import Amvon.Design
import Amvon.Automation

/// Runs slides and actions in time with sound.
Item {
    id: root
    readonly property real smallestWidth: 720
    readonly property real smallestHeight: 440
    /// Points per second; zero means that everything fits.
    property real chosenScale: 0
    readonly property real lane: 44
    readonly property real ruler: 26
    readonly property real span: Math.max(page.end, 10, Math.ceil(page.position / 10) * 10) * 1.04
    readonly property real fit: track.width > 0 ? track.width / span : 1
    readonly property real perSecond: Math.max(chosenScale, fit)
    function zoom(by) { const k = perSecond * by, middle = (track.contentX + track.width / 2) / perSecond; chosenScale = k <= fit ? 0 : Math.min(400, k); track.contentX = Math.max(0, Math.min(track.contentWidth - track.width, middle * perSecond - track.width / 2)) }
    /// Whoever types gives up the field first; the list would hand the keys back to it otherwise.
    function settle() { const f = root.Window.activeFocusItem; if (f && f !== list) f.focus = false; list.forceActiveFocus() }
    Component.onCompleted: settle()
    TimelinePage {
        id: page
        onProblem: t => trouble.say(t)
        onChosenChanged: if (chosen) list.positionViewAtIndex(cues.indexOf(chosen), ListView.Contain)
        onLineChanged: { root.chosenScale = 0; track.contentX = 0 }
    }
    WindowKeys {
        keys: ["Ctrl+Z", "Ctrl+Y", "Ctrl+Shift+Z", "Ctrl+Left"]
        onPressed: k => { if (k === "Ctrl+Z") page.undo(); else if (k === "Ctrl+Left") page.seek(0); else page.redo() }
    }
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
            Choice { id: whose; label: "Choose whose timeline to open"; symbol: "rectangle.on.rectangle"; shown: page.name; menu: null; onClicked: picking.openAt(whose) }
            DSButton { visible: page.other !== ""; text: "Use “" + page.other + "”"; tip: "Open the timeline of the presentation in the main window"; onClicked: page.openOther() }
            Item { Layout.fillWidth: true }
            Choice {
                id: sound
                label: "Sound that plays with this timeline"; symbol: "waveform"; shown: page.audioName; placeholder: "Add sound"
                property var lists: []
                onPressed: lists = page.sounds()
                menu: DSMenu {
                    id: sounds
                    Instantiator {
                        model: sound.lists
                        delegate: DSMenu {
                            id: one
                            required property var modelData
                            title: modelData.name; symbol: "music.note.list"
                            Instantiator { model: one.modelData.items; delegate: DSMenuItem { required property var modelData; text: modelData.name; onTriggered: page.useSound(modelData.id) } onObjectAdded: (i, o) => one.insertItem(i, o); onObjectRemoved: (i, o) => one.removeItem(o) }
                        }
                        onObjectAdded: (i, o) => sounds.insertMenu(i, o)
                        onObjectRemoved: (i, o) => sounds.removeMenu(o)
                    }
                    DSMenuSeparator {}
                    DSMenuItem { text: "Choose a file…"; symbol: "folder"; onTriggered: choosing.open() }
                    DSMenuItem { text: "Remove sound"; symbol: "trash"; enabled: page.audioName !== ""; onTriggered: page.removeSound() }
                }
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
            TextBox {
                id: start
                visible: page.follows
                implicitWidth: 108; horizontalAlignment: TextInput.AlignHCenter
                Accessible.name: "Timecode at the beginning"
                Binding { target: start; property: "text"; value: page.start; when: !start.activeFocus; restoreMode: Binding.RestoreNone }
                onEditingFinished: { page.setStart(text); text = page.start }
                Tip { text: "Timecode at which this timeline begins"; shown: start.hovered && !start.activeFocus }
            }
        }
        Hairline { Layout.fillWidth: true }
        RowLayout {
            Layout.fillWidth: true; Layout.preferredHeight: root.ruler + 3 * root.lane + 30; Layout.maximumHeight: root.ruler + 3 * root.lane + 30
            spacing: 0
            Column {
                Layout.preferredWidth: 84; Layout.alignment: Qt.AlignTop
                Item { width: 1; height: root.ruler }
                Repeater { model: ["Slides", "Actions", "Sound"]; Text { required property string modelData; x: DS.space.l; height: root.lane; verticalAlignment: Text.AlignVCenter; text: modelData; font: DS.small; color: DS.ink3 } }
                Row { x: DS.space.l - 7; IconButton { symbol: "minus.magnifyingglass"; label: "Show more time"; size: 26; onClicked: root.zoom(1 / 1.6) } IconButton { symbol: "plus.magnifyingglass"; label: "Show more detail"; size: 26; onClicked: root.zoom(1.6) } }
            }
            Flickable {
                id: track
                Layout.fillWidth: true; Layout.fillHeight: true; Layout.rightMargin: DS.space.l
                contentWidth: Math.max(width, root.span * root.perSecond); contentHeight: height
                clip: true; boundsBehavior: Flickable.StopAtBounds; flickableDirection: Flickable.HorizontalFlick; acceptedButtons: Qt.NoButton
                ScrollBar.horizontal: SlimScrollBar { orientation: Qt.Horizontal }
                WheelHandler { acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad; onWheel: e => { if (e.modifiers & Qt.ControlModifier) { root.zoom(e.angleDelta.y > 0 ? 1.2 : 1 / 1.2); return } const by = e.pixelDelta.x || e.pixelDelta.y || e.angleDelta.x || e.angleDelta.y; track.contentX = Math.max(0, Math.min(track.contentWidth - track.width, track.contentX - by)) } }
                Rectangle { x: track.contentX; y: root.ruler + 2; width: track.width; height: root.lane - 4; radius: DS.radius.s; color: DS.well }
                Rectangle { x: track.contentX; y: root.ruler + root.lane + 2; width: track.width; height: root.lane - 4; radius: DS.radius.s; color: DS.well }
                Rectangle { x: track.contentX; y: root.ruler + 2 * root.lane + 2; width: track.width; height: root.lane - 4; radius: DS.radius.s; color: DS.well }
                TapHandler { onTapped: { page.pickNothing(); root.settle() } }
                TimeRuler { id: times; x: track.contentX; width: track.width; height: root.ruler; from: track.contentX / root.perSecond; perSecond: root.perSecond; ink: DS.line2; words: DS.ink3; font: DS.caption; Accessible.role: Accessible.StaticText; Accessible.name: "Time ruler" }
                MouseArea { x: track.contentX; width: track.width; height: root.ruler; onPressed: e => page.seek((x + e.x) / root.perSecond); onPositionChanged: e => page.seek((x + e.x) / root.perSecond) }
                SoundWave { x: track.contentX; y: root.ruler + 2 * root.lane; width: track.width; height: root.lane; owner: page; from: track.contentX / root.perSecond; perSecond: root.perSecond; ink: DS.line3 }
                Repeater {
                    model: page.cues
                    Item {
                        id: block
                        required property string key
                        required property real time
                        required property string timeText
                        required property string title
                        required property string label
                        required property string symbol
                        required property bool isSlide
                        required property var tint
                        required property real room
                        required property bool isChosen
                        x: Math.max(0, (time + (isChosen ? page.dragged : 0)) * root.perSecond); y: root.ruler + (isSlide ? 0 : root.lane) + 4
                        width: Math.max(12, Math.min(isSlide ? 1e9 : 170, room * root.perSecond - 2)); height: root.lane - 8
                        Accessible.role: Accessible.ListItem; Accessible.name: timeText + ", " + title; Accessible.selected: isChosen
                        Rectangle { anchors.fill: parent; radius: DS.radius.s; color: block.isChosen ? DS.pressed : over.hovered ? DS.hover : DS.raised }
                        Item {
                            anchors.fill: parent; clip: true
                            Rectangle { width: 3; height: parent.height; color: block.tint || DS.ink4; topLeftRadius: 3; bottomLeftRadius: 3 }
                            Row {
                                x: 3 + DS.space.s; anchors.verticalCenter: parent.verticalCenter; spacing: DS.space.s
                                Symbol { visible: !block.isSlide; anchors.verticalCenter: parent.verticalCenter; name: block.symbol; size: 13; color: DS.ink3 }
                                Text { anchors.verticalCenter: parent.verticalCenter; width: Math.max(0, Math.min(implicitWidth, block.width - 3 - 2 * DS.space.s - (block.isSlide ? 0 : 19))); text: block.label; font: DS.caption; color: DS.ink; elide: Text.ElideRight }
                            }
                        }
                        Rectangle { visible: block.isChosen; anchors.fill: parent; radius: DS.radius.s; color: "transparent"; border.color: "#ffffff"; border.width: 1.5 }
                        HoverHandler { id: over }
                        Tip { text: block.timeText + ": " + block.title; shown: over.hovered && !drag.active }
                        TapHandler { acceptedButtons: Qt.LeftButton; onTapped: e => { root.settle(); page.pick(block.key, point.modifiers & Qt.ControlModifier, point.modifiers & Qt.ShiftModifier) } }
                        TapHandler { acceptedButtons: Qt.RightButton; onTapped: { if (!block.isChosen) page.pick(block.key, false, false); menu.key = block.key; menu.popup() } }
                        DragHandler { id: drag; target: null; yAxis.enabled: false; dragThreshold: 3; property real began: 0; onActiveChanged: { if (active) { began = centroid.scenePressPosition.x; root.settle() } else page.drop() } onCentroidChanged: if (active) page.drag(block.key, (centroid.scenePosition.x - began) / root.perSecond) }
                    }
                }
                Rectangle { x: page.position * root.perSecond - 0.75; y: 12; width: 1.5; height: root.ruler + 3 * root.lane - 12; color: "#ffffff" }
            }
        }
        Hairline { Layout.fillWidth: true }
        ListView {
            id: list
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.leftMargin: DS.space.m
            model: page.cues; clip: true; spacing: 2; topMargin: DS.space.m; bottomMargin: DS.space.m
            boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
            activeFocusOnTab: true
            currentIndex: -1 // or the first row would take the keys
            ScrollBar.vertical: SlimScrollBar {}
            WheelScroll { flickable: list }
            Keys.onUpPressed: page.step(-1)
            Keys.onDownPressed: page.step(1)
            Keys.onDeletePressed: page.remove()
            Keys.onPressed: e => { if (Qt.platform.os === "osx" && e.key === Qt.Key_Backspace) { page.remove(); e.accepted = true } }
            delegate: ListRow {
                id: row
                required property string key
                required property string timeText
                required property string title
                required property var command
                required property bool isChosen
                width: list.width - DS.space.m
                selected: isChosen
                Accessible.name: timeText + ", " + title; Accessible.selected: isChosen
                property int held: 0
                onClicked: { root.settle(); page.pick(key, held & Qt.ControlModifier, held & Qt.ShiftModifier); held = 0 }
                CueTime { Layout.preferredWidth: 84; value: row.timeText; onTaken: t => page.setTime(row.key, t) }
                ActionField { Layout.fillWidth: true; framed: false; command: row.command; onPicked: c => page.setCommand(row.key, c) }
                PointHandler { parent: row; onActiveChanged: if (active) row.held = point.modifiers }
                TapHandler { parent: row; acceptedButtons: Qt.RightButton; onTapped: { if (!row.isChosen) page.pick(row.key, false, false); menu.key = row.key; menu.popup() } }
            }
            EmptyState { anchors.fill: parent; visible: list.count === 0; symbol: "record.circle"; title: "No cues yet"; hint: "Press Record, then Play, and run the show." }
        }
        Hairline { Layout.fillWidth: true }
        RowLayout {
            Layout.margins: DS.space.m; spacing: DS.space.xs
            DSButton { id: adding; text: "Add cue at " + page.positionText; symbol: "plus"; onClicked: { adder.active = true; adder.item.open() } Loader { id: adder; active: false; sourceComponent: ActionPicker { anchor: adding; above: true; onPicked: c => { close(); page.add(c) } onClosed: adder.active = false } } }
            IconButton { symbol: "trash"; label: "Delete"; enabled: page.hasSelection; onClicked: page.remove() }
            Item { Layout.fillWidth: true }
            Text { Layout.rightMargin: DS.space.m; text: page.countText; font: DS.small; color: DS.ink3 }
        }
    }
    PresentationPicker { id: picking; owner: page }
    DSMenu {
        id: menu
        property string key
        DSMenuItem { text: "Play from here"; symbol: "play"; onTriggered: page.playFrom(menu.key) }
        DSMenuItem { text: "Delete"; symbol: "trash"; danger: true; onTriggered: page.remove() }
    }
    FileDialog { id: choosing; title: "Choose the sound for this timeline"; nameFilters: ["Sound (*.wav *.aif *.aiff *.mp3 *.m4a *.aac *.flac *.ogg *.wma)", "All files (*)"]; onAccepted: page.useFile(selectedFile) }
    Modal {
        id: trouble
        property string words
        function say(t) { words = t; open() }
        width: 380
        Text { x: DS.space.xxl; width: parent.width - 2 * DS.space.xxl; topPadding: DS.space.xxl; text: trouble.words; font: DS.display(14); color: DS.ink; wrapMode: Text.Wrap }
        footer: [ DSButton { text: "OK"; kind: "primary"; focus: true; onClicked: trouble.close() } ]
    }
}
