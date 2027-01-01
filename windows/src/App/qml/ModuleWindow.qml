import QtQuick
import Amvon.Design

/// Frame for windows opened by modules: black ground, title, content in one panel. The view may wish for a size with `preferredWidth` and `preferredHeight`, and say with `smallestWidth` and `smallestHeight` how little room it can live with.
AppWindow {
    id: root
    property url view
    property string name
    /// Given to the view when it is made.
    property var properties: ({})
    width: loader.item && loader.item.preferredWidth ? loader.item.preferredWidth : 1000
    height: loader.item && loader.item.preferredHeight ? loader.item.preferredHeight : 680
    minimumWidth: loader.item && loader.item.smallestWidth ? loader.item.smallestWidth + 16 : 480
    minimumHeight: loader.item && loader.item.smallestHeight ? loader.item.smallestHeight + 48 : 320
    Text { anchors.horizontalCenter: parent.horizontalCenter; height: 40; verticalAlignment: Text.AlignVCenter; text: root.title; font: DS.display(13); color: DS.ink }
    Panel { anchors { fill: parent; topMargin: 40; leftMargin: 8; rightMargin: 8; bottomMargin: 8 } Loader { id: loader; anchors.fill: parent; Component.onCompleted: setSource(root.view, root.properties) } }
    WindowPlace { name: "Window " + root.name; window: root }
    Notice {}
}
