import QtQuick
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design

/// The slide on the screen, and the ones beside it a click away.
RowLayout {
    id: root
    readonly property bool isOn: App.live.slideTitle !== ""
    spacing: DS.space.s
    IconButton { size: 28; enabled: root.isOn; symbol: "chevron.left"; label: "Previous slide"; onClicked: App.commands.perform({ previousSlide: {} }) }
    ColumnLayout {
        Layout.fillWidth: true; Layout.minimumHeight: 34; spacing: 1
        Text { Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; text: root.isOn ? App.live.slideTitle : "No slide on the screen"; font: root.isOn ? DS.strong : DS.small; color: root.isOn ? DS.ink : DS.ink3; elide: Text.ElideMiddle }
        Text { Layout.fillWidth: true; visible: text !== ""; horizontalAlignment: Text.AlignHCenter; text: App.live.slidePlace; font: DS.caption; color: DS.ink3; elide: Text.ElideMiddle }
    }
    IconButton { size: 28; enabled: root.isOn; symbol: "chevron.right"; label: "Next slide"; onClicked: App.commands.perform({ nextSlide: {} }) }
}
