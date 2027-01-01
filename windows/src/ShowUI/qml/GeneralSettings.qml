import QtQuick
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.Render
import Amvon.ShowUI

ColumnLayout {
    spacing: DS.space.m
    SectionLabel { text: "Presentations" }
    Field { title: "Size of new slides"; SizePicker { size: Show.options.slideSize; onChanged: s => Show.options.slideSize = s } }
    Field { title: "Transition between slides"; TransitionFields { look: "pill"; label: "Transition between slides"; value: Show.options.transition; onTaken: v => Show.options.transition = v } }
    SectionLabel { text: "Showing"; Layout.topMargin: DS.space.l }
    Field { title: "A slide goes on air with"; Segments { items: [{ value: true, title: "One click" }, { value: false, title: "Double-click" }]; value: Show.options.clickShows; onPicked: v => Show.options.clickShows = v } }
    Toggle { Layout.fillWidth: true; text: "After the last slide, go on with the playlist"; checked: Show.options.continuesPlaylist; onToggled: Show.options.continuesPlaylist = checked }
    Toggle { Layout.fillWidth: true; text: "Edits change the slide on air at once"; checked: Show.options.updatesLive; onToggled: Show.options.updatesLive = checked }
    Toggle { Layout.fillWidth: true; visible: App.ui.hasTray; text: "Show the screen and the music beside the clock of Windows"; checked: App.ui.showsTray; onToggled: App.ui.showsTray = checked }
    SectionLabel { text: "Thumbnails"; Layout.topMargin: DS.space.l }
    Toggle { Layout.fillWidth: true; text: "Draw slides in the theme of the current look"; checked: Show.options.usesTheme; onToggled: Show.options.usesTheme = checked }
    Toggle { Layout.fillWidth: true; text: "Show background pictures and videos"; checked: Show.options.showsMedia; onToggled: Show.options.showsMedia = checked }
    Field { title: "Size"; SlimSlider { label: "Thumbnail size"; from: 120; to: 520; value: Show.options.size; onMoved: Show.options.size = value; Layout.preferredWidth: 180 } }
}
