import QtQuick
import QtQuick.Layouts
import Amvon.Core
import Amvon.Design
import Amvon.Render

/// The picture or video an object is filled with.
ColumnLayout {
    id: root
    property var sheet
    readonly property var now: sheet.now
    readonly property var media: now.media || ({})
    function choose() { App.choose({ title: "Choose an image or video", kinds: ["image", "video"] }, urls => root.sheet.putFile(urls[0])) }
    Layout.fillWidth: true
    spacing: DS.space.m
    RowLayout {
        spacing: DS.space.m
        SlideThumbnail { visible: root.media.missing === false; implicitWidth: 64; implicitHeight: 40; radius: DS.radius.s; slide: root.media.picture }
        Item { visible: root.media.missing !== false; implicitWidth: 64; implicitHeight: 40; Symbol { anchors.centerIn: parent; name: "questionmark.folder"; size: 20; color: DS.warn } }
        Text { Layout.fillWidth: true; text: root.media.missing ? root.media.name + " was not found" : root.media.name || ""; font: DS.small; color: root.media.missing ? DS.warn : DS.ink2; wrapMode: Text.WrapAnywhere; maximumLineCount: 2; elide: Text.ElideRight }
    }
    MenuButton {
        Layout.fillWidth: true; implicitWidth: 72
        label: "Change media"; text: "Change…"
        entries: () => { const bin = root.sheet.menu("bin"), first = [{ id: "file", title: "Choose a file…" }]; return bin.length ? first.concat([{ title: "From the media bin", items: bin }]) : first }
        onChosen: id => { if (id === "file") root.choose(); else root.sheet.putMedia(id) }
    }
    Remark { visible: root.media.isVideo === true; font: DS.caption; text: "Shown as a still picture in the editor." }
    SheetChoice { label: "How it fills"; sheet: root.sheet; key: "mediaScaling"; items: [[0, "Fit inside"], [1, "Fill and crop"], [2, "Stretch"]] }
    SheetChoice { visible: root.now.mediaScaling === 0 || root.now.mediaScaling === 1; label: "Keep in view"; sheet: root.sheet; key: "mediaAlignment"; items: [[0, "Middle"], [1, "Top left"], [2, "Top"], [3, "Top right"], [4, "Right"], [5, "Bottom right"], [6, "Bottom"], [7, "Bottom left"], [8, "Left"]] }
    Check { visible: root.now.mediaScaling === 0; sheet: root.sheet; key: "mediaBlurs"; text: "Blurred edges" }
    RowLayout {
        spacing: 2
        Flip { sheet: root.sheet; what: "mediaMirrorX"; symbol: "arrow.left.and.right.righttriangle.left.righttriangle.right"; label: "Mirror picture left to right" }
        Flip { sheet: root.sheet; what: "mediaMirrorY"; symbol: "arrow.up.and.down.righttriangle.up.righttriangle.down"; label: "Mirror picture top to bottom" }
        Item { Layout.fillWidth: true }
        Check { Layout.fillWidth: false; sheet: root.sheet; key: "mediaCrops"; text: "Crop" }
    }
    Pairs {
        visible: root.now.mediaCrops === true
        NumberField { sheet: root.sheet; key: "cropLeft"; factor: 100; caption: "Left"; label: "Cut off: left"; unit: "%"; from: 0; to: Math.max(0, 95 - (root.now.cropRight || 0) * 100); decimals: 0 }
        NumberField { sheet: root.sheet; key: "cropRight"; factor: 100; caption: "Right"; label: "Cut off: right"; unit: "%"; from: 0; to: Math.max(0, 95 - (root.now.cropLeft || 0) * 100); decimals: 0 }
        NumberField { sheet: root.sheet; key: "cropTop"; factor: 100; caption: "Top"; label: "Cut off: top"; unit: "%"; from: 0; to: Math.max(0, 95 - (root.now.cropBottom || 0) * 100); decimals: 0 }
        NumberField { sheet: root.sheet; key: "cropBottom"; factor: 100; caption: "Bottom"; label: "Cut off: bottom"; unit: "%"; from: 0; to: Math.max(0, 95 - (root.now.cropTop || 0) * 100); decimals: 0 }
    }
}
