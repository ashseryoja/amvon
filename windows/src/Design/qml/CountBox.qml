import QtQuick

/// A whole number. `zero`: what it is called when there is none; an empty field means the same.
/// `CountBox { label: "Lines per slide"; count: o.lines; from: 1; to: 12; zero: "As written"; onPicked: v => o.lines = v }`
NumberBox {
    property int count
    property string zero
    signal picked(int count)
    optional: zero !== ""; placeholderText: zero; placeholderTextColor: DS.ink3
    value: optional && count === 0 ? undefined : count
    from: 1
    implicitWidth: 64
    onChanged: v => picked(isNaN(v) ? 0 : v)
}
