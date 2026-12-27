import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Screens

/// The page “Screens” of the settings.
ColumnLayout {
    id: root
    spacing: DS.space.s
    Toggle { Layout.fillWidth: true; implicitHeight: 18; text: "Turn Audience on when Amvon opens"; checked: Setup.turnsOnAudience; onToggled: Setup.turnsOnAudience = checked }
    Toggle { Layout.fillWidth: true; implicitHeight: 18; text: "Turn Stage on when Amvon opens"; checked: Setup.turnsOnStage; onToggled: Setup.turnsOnStage = checked }
    Toggle { Layout.fillWidth: true; implicitHeight: 18; text: "Space and arrow keys change slides from an output window"; checked: Setup.controlsSlides; onToggled: Setup.controlsSlides = checked }
    SectionLabel { Layout.topMargin: DS.space.l; text: "Drawing speed" }
    Field { title: "Drawing a slide, slowest"; Text { text: Setup.speed.draw; font: DS.body; color: DS.ink3 } }
    Field { title: "Interface held up, slowest"; Text { text: Setup.speed.main; font: DS.body; color: Setup.speed.isLate ? DS.warn : DS.ink3 } }
    Timer { interval: 1000; repeat: true; triggeredOnStart: true; running: root.visible; onTriggered: Setup.measureSpeed() }
    DSButton { Layout.topMargin: DS.space.l; kind: "outline"; text: "Screens, Looks and layouts…"; onClicked: Setup.open("screens") }
}
