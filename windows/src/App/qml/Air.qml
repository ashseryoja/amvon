import QtQuick
import Amvon.Design

/// Output switch. Red means people can see it.
DSButton {
    id: root
    property string title
    property bool on: false
    kind: on ? "live" : "outline"
    text: title
    dot: on ? "#ffffff" : DS.ink4
    Accessible.name: title + (on ? ", on" : ", off")
    tip: on ? title + " output is on. Click to turn it off." : "Turn " + title.toLowerCase() + " output on"
}
