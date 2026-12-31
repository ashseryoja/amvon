import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design
import Amvon.LiveTools

/// Media for a step: from the bins, or any file.
MenuButton {
    id: root
    required property MacroEdit edit
    required property Questions questions
    property string step
    property var field: ({})
    label: field.label || ""; text: field.shown || ""
    /// Names of the choices while the list is open.
    property var found: []
    entries: () => {
        found = []
        const lists = edit.bins(field.audio === true).map(b => ({ title: b.title, symbol: field.audio ? "music.note.list" : "photo.on.rectangle", enabled: b.items.length > 0,
            items: b.items.map(i => ({ id: found.push(i.value) - 1, title: i.title, checked: i.path === field.value })) }))
        return lists.concat([{ line: true }, { id: -1, title: "Choose a file…", symbol: "folder" }])
    }
    onChosen: n => { if (n < 0) questions.media(field.audio === true, f => edit.setMediaFile(step, f)); else edit.setMedia(step, found[n]) }
}
