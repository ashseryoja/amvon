import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Interchange

/// The gathered places, ready to be copied.
Item {
    id: root
    implicitHeight: 57
    Accessible.role: Accessible.Grouping; Accessible.name: "Gathered places"
    Hairline { width: parent.width }
    RowLayout {
        anchors { fill: parent; topMargin: 1; leftMargin: DS.space.l; rightMargin: DS.space.l }
        spacing: DS.space.m
        Text { visible: Bible.picks.length === 0; Layout.fillWidth: true; text: "Click verses, or type a place and press ↩. A click on an empty place ends it."; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight }
        ListView {
            id: list
            visible: Bible.picks.length > 0; Layout.fillWidth: true; Layout.preferredHeight: 30
            orientation: ListView.Horizontal; spacing: DS.space.s; clip: true; boundsBehavior: Flickable.StopAtBounds
            model: Bible.picks
            onCountChanged: positionViewAtEnd()
            WheelScroll { flickable: list; horizontal: true }
            delegate: Rectangle {
                id: place
                required property string modelData
                required property int index
                width: words.implicitWidth + DS.space.m + 2 + 22 + 3; height: 30; radius: 15; color: DS.raised
                Text { id: words; x: DS.space.m; anchors.verticalCenter: parent.verticalCenter; text: place.modelData; font: DS.small; color: DS.ink }
                MouseArea { anchors { left: parent.left; right: words.right; top: parent.top; bottom: parent.bottom } hoverEnabled: true; onClicked: Bible.open(place.modelData); Tip { text: "Go there"; shown: parent.containsMouse } }
                IconButton { anchors { right: parent.right; rightMargin: 3; verticalCenter: parent.verticalCenter } symbol: "xmark"; label: "Remove " + place.modelData; tint: DS.ink3; size: 22; onClicked: Bible.unpick(place.index) }
            }
        }
        DSButton { visible: Bible.picks.length > 0; text: "Clear"; kind: "outline"; tip: "Forget these places"; onClicked: Bible.gather(false) }
        DSButton { text: "Copy"; symbol: "doc.on.doc"; kind: "primary"; enabled: Bible.picks.length > 0; tip: "Copy as slides in the look of the Bible"; key: Fonts.main + "C"; onClicked: Bible.copy() }
    }
}
