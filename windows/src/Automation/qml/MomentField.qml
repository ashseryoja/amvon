import QtQuick
import QtQuick.Window
import Amvon.Design
import Amvon.Automation

/// The date and time of the open event, with seconds: type it, or change the part under the cursor with the up and down arrows.
TextBox {
    id: root
    required property CalendarPage owner
    function step(by) { if (!owner.writeTime(text)) return; text = owner.time; const at = owner.stepTime(cursorPosition, by); text = owner.time; select(at[0], at[1]) }
    function commit() { owner.writeTime(text); text = owner.time; isWrong = false }
    implicitWidth: Math.ceil(metrics.advanceWidth(owner.time)) + 2 * DS.space.m + 10
    Accessible.name: owner.isWeekly ? "Time" : "Date and time"
    Component.onCompleted: text = owner.time
    Connections { target: root.owner; function onChanged() { if (!root.activeFocus) root.text = root.owner.time } }
    onTextEdited: isWrong = false
    onEditingFinished: commit()
    Window.onActiveChanged: if (!Window.active && activeFocus) commit()
    Keys.onUpPressed: step(1)
    Keys.onDownPressed: step(-1)
    FontMetrics { id: metrics; font: root.font }
    Tip { text: "Type, or use the up and down arrows"; shown: root.hovered && !root.activeFocus }
}
