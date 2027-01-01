import QtQuick
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.Render
import Amvon.ShowUI

ColumnLayout {
    spacing: DS.space.m
    SectionLabel { text: "Presentations" }
    Field { title: "Size of new slides"; SizePicker { size: Show.slideSize; onChanged: s => Show.slideSize = s } }
    Field { title: "Transition between slides"; TransitionFields { look: "pill"; label: "Transition between slides"; value: Show.transition; onTaken: v => Show.transition = v } }
    SectionLabel { text: "Showing"; Layout.topMargin: DS.space.l }
    Field { title: "A slide goes on air with"; Segments { items: [{ value: true, title: "One click" }, { value: false, title: "Double-click" }]; value: Show.clickShows; onPicked: v => Show.clickShows = v } }
    Toggle { Layout.fillWidth: true; text: "After the last slide, go on with the playlist"; checked: Show.continuesPlaylist; onToggled: Show.continuesPlaylist = checked }
    Toggle { Layout.fillWidth: true; text: "Edits change the slide on air at once"; checked: Show.updatesLive; onToggled: Show.updatesLive = checked }
    Toggle { Layout.fillWidth: true; visible: App.ui.hasTray; text: "Show the screen and the music beside the clock of Windows"; checked: App.ui.showsTray; onToggled: App.ui.showsTray = checked }
    SectionLabel { text: "Thumbnails"; Layout.topMargin: DS.space.l }
    Toggle { Layout.fillWidth: true; text: "Draw slides in the theme of the current look"; checked: Show.usesTheme; onToggled: Show.usesTheme = checked }
    Toggle { Layout.fillWidth: true; text: "Show background pictures and videos"; checked: Show.showsMedia; onToggled: Show.showsMedia = checked }
    Field { title: "Size"; SlimSlider { label: "Thumbnail size"; from: 120; to: 520; value: Show.size; onMoved: Show.size = value; Layout.preferredWidth: 180 } }
}
