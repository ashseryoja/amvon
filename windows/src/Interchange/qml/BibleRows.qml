import QtQuick
import QtQuick.Controls.Basic
import Amvon.Design
import Amvon.Interchange

/// A list that moves only to bring a chosen row into sight, and leaves alone what is there already. What its rows leave free is an empty place.
ListView {
    id: root
    property real inset: DS.space.s
    topMargin: inset; bottomMargin: inset; leftMargin: inset; rightMargin: inset
    boundsBehavior: Flickable.StopAtBounds
    clip: true; reuseItems: true; keyNavigationEnabled: false; focusPolicy: Qt.NoFocus
    currentIndex: -1; highlightFollowsCurrentItem: false
    readonly property real rowWidth: width - 2 * inset
    /// A row half hidden at the edge comes in by itself, one from far away with its surroundings.
    function reveal(row) {
        if (row < 0 || row >= count) return
        forceLayout()
        const i = itemAtIndex(row)
        positionViewAtIndex(row, i && i.y + i.height > contentY && i.y < contentY + height ? ListView.Contain : ListView.Center)
        returnToBounds()
    }
    function toTop() { contentY = originY - topMargin }
    ScrollBar.vertical: SlimScrollBar {}
    WheelScroll { flickable: root }
    // Over the list itself, which would take the click, and under its rows.
    Component.onCompleted: contentItem.z = 1
    Blank { parent: root; anchors.fill: parent; z: 0 }
}
