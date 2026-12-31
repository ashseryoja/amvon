import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Amvon.Design
import Amvon.Screens

/// Where the picture of an output goes, how large it is, and what goes along.
Columns {
    id: root
    readonly property var page: Setup.screens
    readonly property var t: page.target
    readonly property bool isSignal: t.kind === "ndi"
    readonly property bool isDisplay: t.kind === "display"
    first: [
        Field { title: "Output"; SetupChoice { implicitWidth: 230; label: "Output"; name: "output"; text: root.t.title || "" } },
        Field { visible: root.isSignal; title: "Name"; NameBox { implicitWidth: 230; label: "Signal name"; name: root.t.signalName || ""; onRenamed: n => root.page.put("signalName", n) } },
        Field { visible: root.isSignal; title: "Format"; SetupChoice { implicitWidth: 230; label: "Format"; name: "format"; text: root.t.isOwnFormat ? "Own size" : root.t.format || "" } },
        Field {
            visible: !root.isSignal || !!root.t.isOwnFormat; title: "Size"
            NumberBox { implicitWidth: 62; label: "Width"; from: 16; to: 8192; value: root.t.width || 0; onChanged: v => root.page.put("width", v) }
            Times {}
            NumberBox { implicitWidth: 62; label: "Height"; from: 16; to: 8192; value: root.t.height || 0; onChanged: v => root.page.put("height", v) }
            IconMenu { symbol: "chevron.down"; label: "Common sizes"; name: "size" }
        },
        Field { visible: root.isSignal && !!root.t.isOwnFormat; title: "Frame rate"; SetupChoice { implicitWidth: 110; label: "Frames per second"; name: "rate"; text: root.t.rate || "" } },
        Field {
            title: "Delay"
            NumberBox { implicitWidth: 48; label: "Delay in frames"; from: 0; to: 60; value: root.t.delay || 0; onChanged: v => root.page.put("delay", v) }
            Text { text: "frames"; font: DS.body; color: DS.ink3 }
        }
    ]
    second: [
        Field { visible: root.isDisplay; title: "Fills"; SetupChoice { implicitWidth: 150; label: "Part of the display"; name: "part"; text: root.t.part || "" } },
        Text { visible: root.isDisplay && !!root.t.isOwnPart; Layout.fillWidth: true; text: "Left, top, width, height, %"; font: DS.body; color: DS.ink2; elide: Text.ElideRight },
        RowLayout {
            visible: root.isDisplay && !!root.t.isOwnPart; Layout.fillWidth: false; Layout.alignment: Qt.AlignRight; spacing: DS.space.s
            Repeater {
                model: [["Left", "partLeft", 0], ["Top", "partTop", 0], ["Width", "partWidth", 2], ["Height", "partHeight", 2]]
                NumberBox { required property var modelData; implicitWidth: 54; label: modelData[0]; from: modelData[2]; to: 100; decimals: 1; value: root.t[modelData[1]] || 0; onChanged: v => root.page.put(modelData[1], v) }
            }
        },
        GridLayout {
            visible: root.isDisplay && !root.t.isOwnPart && !root.t.isWhole
            Layout.fillWidth: false; Layout.alignment: Qt.AlignRight; Layout.preferredWidth: 150; Layout.preferredHeight: 84
            columns: root.t.partColumns || 1; rowSpacing: 2; columnSpacing: 2
            Repeater {
                model: root.isDisplay && !root.t.isOwnPart && !root.t.isWhole ? root.t.partColumns * root.t.partRows : 0
                AbstractButton {
                    id: cell
                    required property int index
                    readonly property bool on: index === root.t.partCell
                    Layout.fillWidth: true; Layout.fillHeight: true
                    focusPolicy: Qt.TabFocus
                    Accessible.role: Accessible.RadioButton; Accessible.name: "Part " + (index + 1); Accessible.checked: on
                    onClicked: root.page.put("partCell", index)
                    background: Rectangle { radius: DS.radius.s / 2; color: cell.on ? DS.ink : cell.hovered ? DS.pressed : DS.raised; border.color: DS.line3; border.width: cell.visualFocus ? 1 : 0 }
                    contentItem: Text { horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; text: cell.index + 1; font: DS.small; color: cell.on ? DS.bg : DS.ink3 }
                }
            }
        },
        Toggle {
            id: sound
            visible: root.isSignal; Layout.fillWidth: true; text: "Send sound"; checked: !!root.t.sendsSound
            onToggled: { root.page.put("sendsSound", checked); checked = Qt.binding(() => !!root.t.sendsSound) }
            Tip { text: "Everything Amvon plays goes along with the picture: media, audio, DJ and video inputs"; shown: sound.hovered }
        },
        Field {
            visible: root.isSignal; title: "Groups"
            NameBox { id: groups; implicitWidth: 180; label: "Groups"; placeholderText: "Everyone"; allowsEmpty: true; name: root.t.groups || ""; onRenamed: n => root.page.put("groups", n); Tip { text: "Only receivers in one of these groups see the signal. Separate several with commas."; shown: groups.hovered && !groups.activeFocus } }
        },
        ColumnLayout {
            visible: root.isSignal; Layout.fillWidth: true; Layout.topMargin: DS.space.s; spacing: DS.space.s
            Text { Layout.fillWidth: true; text: root.t.signal || ""; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap }
            Text { Layout.fillWidth: true; text: "NDI® is a registered trademark of Vizrt NDI AB. <a href=\"https://ndi.video/\">ndi.video</a>"; font: DS.caption; color: DS.ink4; linkColor: DS.ink3; wrapMode: Text.Wrap; textFormat: Text.StyledText; onLinkActivated: l => Qt.openUrlExternally(l); HoverHandler { enabled: parent.hoveredLink !== ""; cursorShape: Qt.PointingHandCursor } }
        }
    ]
}
