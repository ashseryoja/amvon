import QtQuick

/// A small number with minus and plus, for what is seldom more than a few. `words` says it another way: `v => v === 0 ? "Never" : v + " letters"`.
Rectangle {
    id: root
    property string label
    property int value
    property int from: 0
    property int to: 100
    property int step: 1
    property var words: v => String(v)
    signal picked(int value)
    function move(by) { const v = Math.max(from, Math.min(to, value + by * step)); if (v !== value) picked(v) }
    implicitHeight: 28; implicitWidth: line.implicitWidth
    radius: height / 2; color: DS.raised
    activeFocusOnTab: true
    border.color: DS.line3; border.width: activeFocus ? 1 : 0
    opacity: enabled ? 1 : 0.35
    Accessible.role: Accessible.SpinBox; Accessible.name: label + ": " + words(value)
    Accessible.onIncreaseAction: move(1); Accessible.onDecreaseAction: move(-1)
    Keys.onUpPressed: move(1); Keys.onRightPressed: move(1)
    Keys.onDownPressed: move(-1); Keys.onLeftPressed: move(-1)
    Row {
        id: line
        IconButton { symbol: "minus"; label: "Less"; size: 28; focusPolicy: Qt.NoFocus; enabled: root.value > root.from; autoRepeat: true; onClicked: root.move(-1) }
        Text { anchors.verticalCenter: parent.verticalCenter; width: Math.max(28, implicitWidth); horizontalAlignment: Text.AlignHCenter; text: root.words(root.value); font: DS.smallFigures; color: DS.ink }
        IconButton { symbol: "plus"; label: "More"; size: 28; focusPolicy: Qt.NoFocus; enabled: root.value < root.to; autoRepeat: true; onClicked: root.move(1) }
    }
}
