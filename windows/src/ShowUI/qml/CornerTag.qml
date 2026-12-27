import QtQuick
import Amvon.Design

/// A small sign in the corner of a slide.
Rectangle {
    property alias symbol: sign.name
    width: 20; height: 16; radius: 8
    Symbol { id: sign; anchors.centerIn: parent; size: 11; color: DS.ink }
}
