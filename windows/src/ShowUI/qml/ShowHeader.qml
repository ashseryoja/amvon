import QtQuick
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.ShowUI

/// Name, arrangement, ways to look at the slides.
PanelHeader {
    id: root
    title: Show.title
    detail: Show.slides.count
    // What there is room for: first the size slider goes, then the name of the arrangement.
    readonly property real needed: 326 + (Show.air.elsewhere ? 200 : 0) + long_.advanceWidth + name.advanceWidth
    TextMetrics { id: long_; font: DS.display(13); text: Show.title }
    TextMetrics { id: name; font: DS.display(13); text: Show.arrangements.name }
    TextMetrics { id: other; font: DS.strong; text: Show.air.elsewhere; elide: Qt.ElideRight; elideWidth: 150 }
    DSButton { visible: Show.air.elsewhere !== ""; kind: "outline"; dot: DS.live; text: other.elidedText; tip: "On air now. Click to go there."; Layout.rightMargin: DS.space.s; onClicked: Show.air.goThere() }
    // Where the slides of a presentation go. White while they are announcements, so that it is seen before the first click.
    ShowChoice { look: "icon"; symbol: Show.slides.announces ? "megaphone.fill" : "megaphone"; active: Show.slides.announces; name: "layer"; label: Show.slides.announces ? "These slides are announcements: they play over the main slides, on their own layer" : "Layer: main slides. Announcements play over them, on a layer of their own" }
    ShowChoice { symbol: "arrow.triangle.swap"; text: root.width >= root.needed ? Show.arrangements.name : ""; name: "arrangement"; label: "Arrangement: the order in which groups are played"; Accessible.name: "Arrangement: " + Show.arrangements.name; Layout.leftMargin: DS.space.xs; Layout.rightMargin: DS.space.xs }
    Segments { iconsOnly: true; items: [{ value: "grid", title: "Grid", symbol: "square.grid.2x2" }, { value: "list", title: "List", symbol: "list.bullet" }, { value: "text", title: "Text only", symbol: "text.alignleft" }]; value: Show.options.style; onPicked: v => Show.options.style = v }
    SlimSlider { visible: root.width >= root.needed + 100; label: "Slide size"; from: 120; to: 520; value: Show.options.size; onMoved: Show.options.size = value; Layout.preferredWidth: 84; Layout.leftMargin: DS.space.s; Layout.rightMargin: DS.space.xs; Tip { text: "Slide size"; key: Fonts.main + "+, " + Fonts.main + "−"; shown: parent.hovered && !parent.pressed } }
    ShowChoice { look: "icon"; symbol: "ellipsis"; label: "View options"; name: "view" }
}
