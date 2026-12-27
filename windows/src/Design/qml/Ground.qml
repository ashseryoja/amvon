import QtQuick

/// The black ground with a breath of light in it. Used once per window, behind the panels.
Item {
    Rectangle { anchors.fill: parent; color: DS.bg }
    Image { anchors.fill: parent; source: "image://ground/main"; fillMode: Image.Stretch; smooth: true }
}
