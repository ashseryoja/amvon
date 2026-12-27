import QtQuick
import Amvon.Design

/// A key as it is printed on the keyboard.
Rectangle {
    property alias key: words.text
    implicitWidth: Math.max(16, words.implicitWidth) + 4; implicitHeight: 16
    radius: DS.radius.s / 2; color: "transparent"; border.color: DS.line2
    Text { id: words; anchors.centerIn: parent; font: DS.text(11, Font.Medium); color: DS.ink2 }
}
