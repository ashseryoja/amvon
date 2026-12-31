import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.LiveTools
import Amvon.Render

ColumnLayout {
    spacing: DS.space.m
    SectionLabel { text: "New timers" }
    Field { title: "Length"; LengthBox { label: "Length: 5:00, 1:30:00, 90s or 5m"; value: Tools.timerSeconds; onTaken: v => Tools.timerSeconds = v } }
    Toggle { Layout.fillWidth: true; Layout.preferredHeight: 20; text: "Keep counting past the end"; checked: Tools.timerOverrun; onToggled: Tools.timerOverrun = checked }
    Field { title: "Look on the screen"; DSButton { text: "Change…"; kind: "outline"; tip: "Opens the look of timers in the Timers panel"; onClicked: Tools.editLook() } }
    SectionLabel { text: "New props"; Layout.topMargin: DS.space.xl }
    Field { title: "Transition"; TransitionFields { Layout.fillWidth: false; Layout.preferredWidth: 260; value: Tools.propTransition; onTaken: v => Tools.propTransition = v } }
    OptionalLength { title: "Hide by themselves"; value: Tools.propAutoClear; onTaken: v => Tools.propAutoClear = v }
    SectionLabel { text: "All props"; Layout.topMargin: DS.space.xl }
    Toggle { Layout.fillWidth: true; Layout.preferredHeight: 20; text: "Show one prop at a time"; checked: Tools.onePropAtATime; onToggled: Tools.onePropAtATime = checked }
}
