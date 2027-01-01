import QtQuick
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.Render
import Amvon.ShowUI

/// What the audience sees, and the buttons that take it away.
Item {
    id: root
    readonly property var screen: Show.options.screen
    readonly property bool hasScreen: !!screen.id
    /// With the slide on the screen and the ones beside it, for places without the slides themselves.
    property bool showsSlide: false
    implicitHeight: column.implicitHeight + 2 * DS.space.l
    ColumnLayout {
        id: column
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: DS.space.l }
        spacing: DS.space.m
        Item {
            id: frame
            visible: root.hasScreen
            readonly property real aspect: root.screen.aspect || 16 / 9
            Layout.fillWidth: true
            implicitHeight: Math.min(260, width / aspect)
            Item {
                id: picture
                anchors.centerIn: parent; width: Math.min(parent.width, parent.height * frame.aspect); height: width / frame.aspect
                OutputView {
                    anchors.fill: parent
                    layer.enabled: true
                    layer.effect: ShaderEffect { property size size: Qt.size(picture.width, picture.height); property real radius: DS.radius.m; fragmentShader: "qrc:/amvon/showui/round.frag.qsb" }
                    screenID: root.screen.id || ""
                    Accessible.role: Accessible.Graphic; Accessible.name: "Preview of " + root.screen.name
                }
                Rectangle { anchors.fill: parent; radius: DS.radius.m; color: "transparent"; border.color: DS.line }
            }
        }
        RowLayout {
            visible: root.hasScreen
            spacing: DS.space.m
            ShowChoice { visible: Show.options.screens.length > 1; symbol: "display"; text: root.screen.name || ""; label: "Screen"; name: "screens" }
            Text { visible: Show.options.screens.length === 1; text: root.screen.name || ""; font: DS.small; color: DS.ink3; elide: Text.ElideRight; Layout.fillWidth: true }
            Item { Layout.fillWidth: true }
            Rectangle { width: 7; height: 7; radius: 3.5; color: App.live.audienceEnabled ? DS.live : DS.ink4 }
            Text { text: App.live.audienceEnabled ? "Live" : "Output off"; font: DS.small; color: App.live.audienceEnabled ? DS.ink : DS.ink3 }
        }
        EmptyState { visible: !root.hasScreen; Layout.fillWidth: true; implicitHeight: 140; symbol: "display"; title: "No screen"; hint: "Add an audience screen in the screen setup." }
        Loader { Layout.fillWidth: true; active: root.showsSlide; visible: active; sourceComponent: SlideSteps {} }
        // One button per layer: bright when something is on it, faint when it is empty.
        RowLayout {
            Layout.fillWidth: true
            spacing: DS.space.xs
            Repeater {
                model: ClearList { id: layers }
                ClearButton { required property int index; required property var model; Layout.fillWidth: true; symbol: model.symbol; key: model.letter; label: "Clear " + model.title.toLowerCase(); on: model.on; onClicked: layers.clear(index) }
            }
            ClearButton { Layout.fillWidth: true; symbol: "xmark"; key: "F1"; label: "Clear everything"; on: layers.any; isAll: true; onClicked: layers.clear(-1) }
        }
    }
}
