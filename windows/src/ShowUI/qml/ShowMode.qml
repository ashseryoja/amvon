import QtQuick
import QtQuick.Controls.Basic
import Amvon.Core
import Amvon.Design
import Amvon.Render
import Amvon.ShowUI

GridView {
    id: grid
    anchors.fill: parent; anchors.margins: DS.space.l
    model: SlideModel { id: slides }
    cellWidth: 240; cellHeight: 160; clip: true
    ScrollBar.vertical: SlimScrollBar {}
    WheelScroll { flickable: grid }
    delegate: Item {
        required property var model
        required property int index
        width: 240; height: 160
        Card {
            width: 228; height: 128; live: App.live.slideCue === parent.model.cue
            SlideThumbnail { anchors.fill: parent; slide: parent.parent.parent.model.slide }
            TapHandler { onTapped: slides.show(index) }
        }
    }
}
