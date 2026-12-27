import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.LiveTools

ScrollColumn {
    id: root
    property alias timer: edited.timer
    TimerEdit { id: edited }
    StyleEdit { id: style; timer: edited.timer }
    ColumnLayout {
        Layout.maximumWidth: 560 - 2 * DS.space.xl; Layout.alignment: Qt.AlignHCenter
        spacing: DS.space.m
        Text { Layout.fillWidth: true; Layout.topMargin: DS.space.l; horizontalAlignment: Text.AlignHCenter; text: edited.time || "–:––"; font: DS.digits(56); fontSizeMode: Text.HorizontalFit; minimumPixelSize: 22; color: edited.color || DS.ink; Accessible.name: "Now " + text }
        RowLayout {
            Layout.alignment: Qt.AlignHCenter; Layout.bottomMargin: DS.space.l; spacing: DS.space.s
            IconButton { symbol: edited.running ? "pause.fill" : "play.fill"; label: edited.running ? "Stop" : "Start"; active: edited.running; onClicked: Tools.toggleTimer(edited.timer) }
            IconButton { symbol: "arrow.counterclockwise"; label: "Reset"; enabled: edited.canReset; onClicked: Tools.resetTimer(edited.timer) }
        }
        TimerFields { Layout.fillWidth: true; edit: edited }
        SectionLabel { text: "Display"; Layout.topMargin: DS.space.l }
        Toggle { Layout.fillWidth: true; text: "Its own format and colours"; checked: style.own; onToggled: style.own = checked }
        TimerStyleFields { visible: style.own; edit: style; hasEnd: edited.hasEnd; overruns: edited.overruns }
        DSButton { Layout.topMargin: DS.space.s; text: "Change how timers look on the screen…"; kind: "outline"; onClicked: Tools.editLook() }
    }
}
