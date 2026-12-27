import QtQuick
import Amvon.Design
/// Red: the audience or the stage sees it now.
Rectangle {
    implicitWidth: 7; implicitHeight: 7; radius: 3.5; color: DS.live
    Accessible.role: Accessible.Indicator; Accessible.name: "On air"
    HoverHandler { id: hover }
    Tip { text: "On air"; shown: hover.hovered }
}
