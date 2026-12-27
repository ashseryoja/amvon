import QtQuick
import QtQuick.Controls.Basic

/// Click, then press the keys: records a shortcut. `value`: {keyCode, modifiers} or null, `title`: how it reads.
/// `onRecorded: s => …` gives the same form, null when it was removed. `user: s => "name of what has it already"`.
AbstractButton {
    id: root
    property var value: null
    property var user: s => ""
    property string problem
    property bool recording: false
    signal recorded(var value)
    implicitWidth: 130; implicitHeight: DS.height.control
    focusPolicy: Qt.StrongFocus
    Accessible.name: "Shortcut"
    onClicked: { recording = true; problem = ""; forceActiveFocus() }
    onRecordingChanged: Fonts.recording = recording
    onActiveFocusChanged: if (!activeFocus) recording = false
    Keys.priority: Keys.BeforeItem
    Keys.onPressed: e => {
        if (!recording) return
        e.accepted = true
        if (e.key === Qt.Key_Escape) { recording = false; return }
        if (e.key === Qt.Key_Backspace && !(e.modifiers & ~Qt.KeypadModifier)) { recording = false; recorded(null); return }
        const s = Fonts.shortcut(e.key, e.modifiers, e.nativeScanCode)
        if (!s) return
        const taken = user(s)
        if (taken) { problem = "Used by " + taken; return }
        recording = false; problem = ""; recorded(s)
    }
    contentItem: Item {
        Text { anchors { left: parent.left; leftMargin: DS.space.m; right: clear.left; verticalCenter: parent.verticalCenter } text: root.problem ? root.problem : root.recording ? "Press the keys…" : root.value ? Fonts.shortcutTitle(root.value) : "No shortcut"; font: DS.body; color: root.problem ? DS.warn : root.value && !root.recording ? DS.ink : DS.ink3; elide: Text.ElideRight }
        IconButton { id: clear; visible: !!root.value && !root.recording; anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter } size: 22; symbol: "xmark"; label: "Remove the shortcut"; onClicked: root.recorded(null) }
    }
    background: Rectangle { radius: DS.radius.s; color: root.hovered ? DS.hover : DS.well; border.color: root.recording ? "#ffffff" : root.visualFocus ? DS.line3 : DS.line }
}
