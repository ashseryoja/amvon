import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// How big the words of a box are: one size, or as big as the box lets them, between two limits.
/// `sheet.now.fit`: {known, fills, size, isEven, smallest, largest, fits, shown}
ColumnLayout {
    id: root
    property var sheet
    readonly property var fit: sheet.now.fit || ({})
    readonly property bool fills: fit.known === true && fit.fills === true
    function change(c) { sheet.set("fit", c) }
    Layout.fillWidth: true
    spacing: DS.space.s
    Segments { items: [{ value: false, title: "Fixed size" }, { value: true, title: "Fill the box" }]; value: root.fit.known ? root.fit.fills : undefined; onPicked: v => root.change({ fills: v }) }
    RowLayout {
        visible: root.fills
        spacing: DS.space.s
        LimitField { Layout.preferredWidth: 10; caption: "Min"; label: "Smallest size"; limit: root.fit.smallest; onLimited: v => root.change({ smallest: v }) }
        LimitField { Layout.preferredWidth: 10; caption: "Max"; label: "Biggest size"; limit: root.fit.largest; onLimited: v => root.change({ largest: v }) }
    }
    LimitSlider { visible: root.fills; Layout.fillWidth: true; smallest: root.fit.smallest; largest: root.fit.largest; onMoved: (big, v) => root.change(big ? { largest: v } : { smallest: v }) }
    RowLayout {
        visible: !root.fills
        spacing: DS.space.m
        SlimSlider { Layout.fillWidth: true; label: "Text size"; from: 10; to: 300; value: root.fit.known ? root.fit.size : 10; onMoved: root.change({ size: Math.round(value) }) }
        LimitField { Layout.fillWidth: false; Layout.preferredWidth: 104; isOptional: false; caption: "Size"; label: "Text size"; limit: root.fit.known && root.fit.isEven ? root.fit.size : undefined; onLimited: v => root.change({ size: v }) }
    }
    RowLayout {
        visible: root.fit.fits === false
        spacing: DS.space.s
        Symbol { name: "exclamationmark.triangle"; size: 13; color: DS.warn }
        Text { Layout.fillWidth: true; text: "The text does not fit its box"; font: DS.small; color: DS.warn; elide: Text.ElideRight }
    }
    Text { visible: root.fills && root.fit.fits !== false && root.fit.shown !== undefined; text: "Now " + Math.round(root.fit.shown || 0); font: DS.small; color: DS.ink3; HoverHandler { id: over } Tip { text: "The size of the letters on this slide"; shown: over.hovered } }
}
