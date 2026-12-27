import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.LiveTools

/// One choice that belongs to a step; `field` says what it is, see `MacroEdit::fields`.
Loader {
    id: root
    required property MacroEdit edit
    required property Questions questions
    property string step
    property var field: ({})
    /// Kinds that take the room that is left.
    readonly property bool grows: ["choice", "media", "presentation", "bytes"].includes(field.type)
    function set(v) { edit.set(step, field.name, v) }
    Layout.fillWidth: grows
    Layout.maximumWidth: grows ? 1000 : implicitWidth
    sourceComponent: ({ choice: choice, segments: segments, number: number, words: words, media: media, presentation: presentation, bytes: bytes })[field.type]
    Component { id: choice; Select { Accessible.description: root.field.label || ""; items: root.field.items || []; value: root.field.value; placeholder: root.field.shown || "Choose…"; onPicked: v => root.set(v) } }
    Component { id: segments; Segments { items: root.field.items || []; value: root.field.value; iconsOnly: root.field.icons === true; onPicked: v => root.set(v) } }
    Component { id: number; NumberBox { implicitWidth: root.field.width || 64; Accessible.name: root.field.label || ""; value: root.field.value || 0; from: root.field.from; to: root.field.to; decimals: root.field.decimals || 0; onChanged: v => root.set(v) } }
    Component { id: words; Text { text: root.field.text || ""; font: DS.small; color: DS.ink3; verticalAlignment: Text.AlignVCenter } }
    Component { id: media; MediaField { edit: root.edit; questions: root.questions; step: root.step; field: root.field } }
    Component { id: presentation; PickList { label: "Presentation"; shown: root.field.shown || ""; value: root.field.value; prompt: "Find a presentation"; nothing: "Nothing found"; find: w => root.edit.presentations(w).map(p => ({ value: p.path, title: p.title, detail: p.library })); onPicked: v => root.edit.set(root.step, "presentation", v) } }
    Component { id: bytes; TextBox { Accessible.name: "Bytes"; placeholderText: "F0 7E 7F F7"; font: DS.mono; text: root.field.value || ""; onEditingFinished: { root.set(text); text = Qt.binding(() => root.field.value || "") } } }
}
