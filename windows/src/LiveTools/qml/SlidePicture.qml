import QtQuick
import Amvon.Design
import Amvon.Render

/// A slide on black, as the audience sees it, at the top of a card.
Rectangle {
    property alias slide: picture.slide
    topLeftRadius: DS.radius.m; topRightRadius: DS.radius.m
    color: DS.bg
    SlideThumbnail { id: picture; anchors.fill: parent; radius: DS.radius.m }
}
