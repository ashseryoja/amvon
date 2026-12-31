import QtQuick
import QtQuick.Controls.Basic

/// The field behind every number, time and other value that is typed: one behaviour in the whole program.
/// A click or Tab chooses all of it, so typing replaces it. Enter, Tab and a click anywhere else take it over, Esc puts back what was there, ↑ and ↓ step (Shift: ten).
/// `NumberBox` and `ValueBox` are made of it.
TextBox {
    id: root
    /// Its name for the tip and for screen readers.
    property string label
    property string tip: label
    /// What stands there while nobody types.
    property string shown
    /// For the low bars of panels.
    property bool small: false
    /// Takes the text over and answers with what to show now.
    property var take: s => s
    /// Every change of the text while it is typed.
    property var typed: s => {}
    /// (text, by) => the text after a step, or null when there is nothing to step.
    property var stepped: null
    readonly property alias isTyping: state.isTyping
    function begin() { forceActiveFocus(Qt.TabFocusReason) }
    /// As Enter does: the text is taken over and the keys go back to the window.
    function finish() { if (activeFocus) focus = false; else state.end() }
    function stepBy(n) { if (!stepped) return; const s = stepped(text, n); if (s === null) return; text = s; if (isTyping) selectAll() }

    implicitWidth: 72; implicitHeight: small ? 28 : DS.height.control
    leftPadding: small ? 7 : DS.space.m; rightPadding: leftPadding
    horizontalAlignment: TextInput.AlignRight
    font: small ? DS.smallFigures : DS.bodyFigures
    opacity: enabled ? 1 : 0.35
    Accessible.name: label
    Binding { target: root; property: "text"; value: root.shown; when: !state.isTyping; restoreMode: Binding.RestoreNone }
    QtObject {
        id: state
        property bool isTyping: false
        property string before
        /// Typing has just begun: the click that began it chooses everything, a later one puts the caret where it is.
        property bool isFresh: false
        function start() { if (isTyping) return; before = root.text; isTyping = true; isFresh = true; root.selectAll() }
        function end() { if (!isTyping) return; isFresh = false; const s = root.take(root.text); isTyping = false; root.text = s === undefined ? root.shown : s }
    }
    // The menu of the right click takes the keys only for a moment.
    onActiveFocusChanged: if (activeFocus) state.start(); else if (focusReason !== Qt.PopupFocusReason) state.end()
    onReleased: { if (state.isFresh && selectedText === "") selectAll(); state.isFresh = false }
    onTextEdited: { state.isFresh = false; typed(text) }
    onAccepted: finish()
    Keys.onEscapePressed: { text = state.before; typed(text); finish() }
    Keys.onUpPressed: e => { if (stepped) stepBy(e.modifiers & Qt.ShiftModifier ? 10 : 1); else e.accepted = false }
    Keys.onDownPressed: e => { if (stepped) stepBy(e.modifiers & Qt.ShiftModifier ? -10 : -1); else e.accepted = false }
    ClickAway { item: root; active: root.activeFocus; onAway: root.finish() }
    Tip { text: root.tip; shown: root.hovered && !root.activeFocus }
}
