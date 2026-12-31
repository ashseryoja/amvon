import QtQuick
import Amvon.Design
import Amvon.Automation

/// What can be done with a cue, on the strip and in the list.
DSMenu {
    id: root
    required property TimelinePage owner
    property string key
    /// Opens the list of actions for this cue; without it the menu does not offer that.
    signal changing(string key)
    property bool changes: false
    function at(cue, isChosen) { if (!isChosen) owner.pick(cue, false, false); key = cue; popup() }
    DSMenuItem { text: "Play from here"; symbol: "play"; onTriggered: root.owner.playFrom(root.key) }
    DSMenuItem { visible: root.changes; height: visible ? implicitHeight : 0; text: "Change action…"; symbol: "bolt"; onTriggered: root.changing(root.key) }
    DSMenuSeparator {}
    DSMenuItem { text: root.owner.deleteText; symbol: "trash"; danger: true; onTriggered: root.owner.remove() }
}
