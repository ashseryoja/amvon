import QtQuick
import Amvon.Design

/// A name that is taken over when typing ends; an empty one is refused unless it means something. `onRenamed: t => …`
TextBox {
    id: root
    property string name
    property string label: "Name"
    property bool allowsEmpty: false
    signal renamed(string name)
    implicitWidth: 220
    Accessible.name: label
    Binding { target: root; property: "text"; value: root.name; when: !root.activeFocus; restoreMode: Binding.RestoreNone }
    onNameChanged: text = name
    onEditingFinished: { const n = text.trim(); if (n === "" && !allowsEmpty) text = name; else if (n !== name) renamed(n) }
    Keys.onEscapePressed: { text = name; focus = false }
}
