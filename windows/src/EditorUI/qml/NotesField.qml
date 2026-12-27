import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design

/// Notes of the slide. They keep whatever styles they came with, and are written down a moment after the last letter.
TextArea {
    id: root
    property var sheet
    readonly property string slide: sheet.now.slideID || ""
    readonly property string stored: sheet.now.notes || ""
    /// The slide these words belong to while they wait to be written down.
    property string owner
    function save() { pause.stop(); if (owner === "") return; const s = owner; owner = ""; sheet.writeNotes(text, s) }
    onStoredChanged: if (owner === "" && text !== stored) text = stored
    onSlideChanged: { save(); if (text !== stored) text = stored }
    onTextEdited: { if (owner === "") owner = slide; pause.restart() }
    onActiveFocusChanged: if (!activeFocus) save()
    Component.onCompleted: text = stored
    Component.onDestruction: save()
    Timer { id: pause; interval: 700; onTriggered: root.save() }
    Layout.fillWidth: true
    implicitHeight: Math.max(88, contentHeight + topPadding + bottomPadding)
    padding: DS.space.m
    wrapMode: TextEdit.Wrap; textFormat: TextEdit.PlainText; selectByMouse: true
    font: DS.body; color: DS.ink; selectionColor: DS.ink; selectedTextColor: DS.bg
    Accessible.name: "Notes"
    background: Rectangle { radius: DS.radius.s; color: DS.well; border.color: root.activeFocus ? DS.line3 : DS.line }
    ContextMenu.menu: TextMenu { field: root }
}
