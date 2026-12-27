import QtQuick
import QtQuick.Layouts
import Amvon.Design
import Amvon.Screens

/// What becomes of the parts of a slide that are empty.
ColumnLayout {
    id: root
    readonly property var t: Setup.screens.target
    readonly property var none: ({ value: "none", title: "None" })
    readonly property var key: ({ value: "key", title: "Key only" })
    spacing: DS.space.m
    Segments { items: root.t.kind === "ndi" ? [root.none, { value: "straight", title: "Straight" }, { value: "premultiplied", title: "Premultiplied" }, root.key] : [root.none, root.key]; value: root.t.alpha; onPicked: v => Setup.screens.put("alpha", v) }
    Text {
        Layout.fillWidth: true; font: DS.small; color: DS.ink3; wrapMode: Text.Wrap
        text: ({ none: "The whole picture with its background.", straight: "Without a background, for laying words over video. The usual choice for vMix, OBS and Resolume.", premultiplied: "Without a background, with colours already multiplied by the transparency.", key: "White where there is a picture and black where there is none, for a keyer." })[root.t.alpha] || ""
    }
}
