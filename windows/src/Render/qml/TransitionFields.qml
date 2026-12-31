import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Render

/// How something changes into the next: the kind and how long it takes. The same for slides, media, props, objects and Looks.
/// `TransitionFields { value: page.transition; onTaken: v => page.transition = v }`: `{kind, duration}` in seconds. With `inherited`, the name of “as set elsewhere”, null may come.
RowLayout {
    id: root
    property var value: ({ kind: 0, duration: 0 })
    property string label: "Transition"
    /// "field", "pill" or "small", as in `MenuButton`.
    property string look: "field"
    property string symbol
    property string inherited
    readonly property bool inherits: inherited !== "" && (value === undefined || value === null || value.inherited === true)
    readonly property int kind: inherits || !value ? 0 : value.kind
    signal taken(var value)
    /// What stands in the list for `inherited`.
    readonly property int fromAbove: -1
    spacing: DS.space.s
    Choice {
        Layout.fillWidth: true; Layout.maximumWidth: root.look === "field" ? Number.POSITIVE_INFINITY : Math.ceil(implicitWidth)
        look: root.look; label: root.label; symbol: root.symbol; most: 150
        items: root.inherited ? [[root.fromAbove, root.inherited]].concat(Transitions.kinds) : Transitions.kinds
        value: root.inherits ? root.fromAbove : root.kind
        onPicked: k => root.taken(k === root.fromAbove ? null : { kind: k, duration: k === 0 ? 0 : root.value && root.value.duration > 0 ? root.value.duration : 0.5 })
    }
    NumberBox {
        visible: !root.inherits && root.kind !== 0
        implicitWidth: small ? 58 : 72; small: root.look === "small"
        label: root.label + ": how long"; unit: "s"; from: Transitions.shortest; to: Transitions.longest; step: 0.5; decimals: 2
        value: root.value ? root.value.duration : 0
        onChanged: v => root.taken({ kind: root.kind, duration: v })
    }
}
