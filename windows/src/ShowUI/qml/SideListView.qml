import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design

/// A list of the sidebar. With Tab it gets the keyboard: arrows go through it, Return opens, Delete takes away, the menu key opens the menu.
ListView {
    id: root
    signal opened(int row)
    signal menuWanted(int row)
    signal removeWanted(int row)
    /// Asked by `ShowKeys`: while true, the arrows are not for the slides.
    readonly property bool takesKeys: activeFocus
    spacing: 2
    leftMargin: DS.space.s; rightMargin: DS.space.s; topMargin: DS.space.s; bottomMargin: DS.space.s
    clip: true
    reuseItems: true
    boundsBehavior: Flickable.StopAtBounds
    acceptedButtons: Qt.NoButton
    activeFocusOnTab: count > 0
    highlightFollowsCurrentItem: false
    onActiveFocusChanged: if (activeFocus && currentIndex < 0) currentIndex = 0
    ScrollBar.vertical: SlimScrollBar {}
    WheelScroll { flickable: root }
    Keys.onPressed: e => {
        if (e.key === Qt.Key_Down || e.key === Qt.Key_Up) { currentIndex = Math.max(0, Math.min(count - 1, currentIndex + (e.key === Qt.Key_Down ? 1 : -1))); positionViewAtIndex(currentIndex, ListView.Contain) }
        else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.key === Qt.Key_Space) opened(currentIndex)
        else if (e.key === Qt.Key_Menu || (e.key === Qt.Key_F10 && e.modifiers & Qt.ShiftModifier)) menuWanted(currentIndex)
        else if (e.key === Qt.Key_Delete || e.key === Qt.Key_Backspace) removeWanted(currentIndex)
        else return
        e.accepted = true
    }
    /// The row under a point of the view, or −1.
    function rowAt(x, y) { return indexAt(20, y + contentY) }
    /// One tip for all rows, so that they stay light while they scroll. Without words it goes.
    function explain(row, words) { if (words) { tip.parent = row; tip.text = words; tip.shown = true } else if (tip.parent === row) tip.shown = false }
    Tip { id: tip }
}
