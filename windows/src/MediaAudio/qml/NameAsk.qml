import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// Asks for a name. `NameAsk { id: ask }` … `ask.ask("Playlist name", "Songs", "Save", name => …)`
Modal {
    id: root
    property string action: "Save"
    property var then
    function ask(question, value, a, f) { title = question; words.text = value; action = a || "Save"; then = f; open(); words.forceActiveFocus(); words.selectAll() }
    function finish() { const name = words.text.trim(); if (name === "") return; const f = then; close(); if (f) f(name) }
    width: 340
    TextBox { id: words; x: DS.space.xxl; width: root.width - 2 * DS.space.xxl; placeholderText: "Name"; Accessible.name: root.title; onAccepted: root.finish() }
    footer: [
        DSButton { text: root.action; kind: "primary"; enabled: words.text.trim() !== ""; onClicked: root.finish() },
        DSButton { text: "Cancel"; kind: "outline"; onClicked: root.close() }
    ]
}
