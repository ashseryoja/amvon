import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// Place, outline and look of the selected objects.
ColumnLayout {
    id: root
    required property var sheet
    readonly property var now: sheet.now
    readonly property bool isOne: now.count === 1
    readonly property bool isLocked: now.locked === true
    /// The kinds of shapes by their numbers in the file.
    readonly property var kind: now.shape
    spacing: DS.space.xl

    ColumnLayout {
        spacing: DS.space.s
        RowLayout {
            spacing: DS.space.s
            TypedField { visible: root.isOne; label: "Object name"; sheet: root.sheet; key: "name" }
            Text { visible: !root.isOne; Layout.fillWidth: true; text: (root.now.count || 0) + " objects"; font: DS.body; color: DS.ink2 }
            IconButton { symbol: root.isLocked ? "lock.fill" : "lock.open"; label: root.isLocked ? "Unlock" : "Lock"; active: root.isLocked; onClicked: root.sheet.set("locked", !root.isLocked) }
            IconButton { readonly property bool on: root.now.hidden === true; symbol: on ? "eye.slash" : "eye"; label: on ? "Show" : "Hide"; active: on; onClicked: root.sheet.set("hidden", !on) }
        }
        Remark { visible: root.isLocked; text: root.isOne ? "Locked. Unlock it to make changes." : "Locked. Unlock them to make changes." }
    }
    // A locked object takes no changes, so nothing here looks as if it did.
    ColumnLayout {
        spacing: DS.space.xl
        enabled: !root.isLocked; opacity: enabled ? 1 : 0.6
        PropertyGroup {
            title: "Position and size"
            Pairs {
                NumberField { sheet: root.sheet; key: "x"; caption: "X" }
                NumberField { sheet: root.sheet; key: "y"; caption: "Y" }
                NumberField { sheet: root.sheet; key: "w"; caption: "W"; label: "Width"; from: 1 }
                NumberField { sheet: root.sheet; key: "h"; caption: "H"; label: "Height"; from: 1 }
            }
            RowLayout {
                spacing: 2
                NumberField { Layout.rightMargin: DS.space.xs; sheet: root.sheet; key: "angle"; caption: "Angle"; unit: "°"; from: -360; to: 360 }
                Flip { sheet: root.sheet; what: "mirrorX"; symbol: "arrow.left.and.right.righttriangle.left.righttriangle.right"; label: "Mirror left to right" }
                Flip { sheet: root.sheet; what: "mirrorY"; symbol: "arrow.up.and.down.righttriangle.up.righttriangle.down"; label: "Mirror top to bottom" }
                Flip { sheet: root.sheet; what: "keeps"; symbol: "aspectratio"; label: "Keep proportions" }
                IconButton { symbol: "arrow.up.left.and.arrow.down.right"; label: "Fill slide"; onClicked: root.sheet.fillSlide() }
            }
            Field {
                title: "Opacity"
                SlimSlider { label: "Opacity"; implicitWidth: 96; value: root.now.opacity === undefined ? 1 : root.now.opacity; onMoved: root.sheet.set("opacity", value) }
                NumberField { Layout.fillWidth: false; Layout.preferredWidth: 66; sheet: root.sheet; key: "opacity"; factor: 100; label: "Opacity"; unit: "%"; from: 0; to: 100; decimals: 0 }
            }
        }
        PropertyGroup {
            id: order
            title: root.now.count > 1 ? "Align to each other" : "Align to the slide"
            // Room for eight in the narrowest column.
            readonly property real tool: Math.min(DS.height.control, Math.floor(width / 8))
            RowLayout {
                spacing: 0
                Repeater {
                    model: [["align.horizontal.left", "Align left", "left"], ["align.horizontal.center", "Align centre", "centerX"], ["align.horizontal.right", "Align right", "right"], ["align.vertical.top", "Align top", "top"], ["align.vertical.center", "Align middle", "centerY"], ["align.vertical.bottom", "Align bottom", "bottom"]]
                    IconButton { required property var modelData; size: order.tool; symbol: modelData[0]; label: modelData[1]; onClicked: root.sheet.align(modelData[2]) }
                }
                IconButton { visible: root.now.count > 2; size: order.tool; symbol: "distribute.horizontal.center"; label: "Distribute horizontally"; onClicked: root.sheet.distribute(true) }
                IconButton { visible: root.now.count > 2; size: order.tool; symbol: "distribute.vertical.center"; label: "Distribute vertically"; onClicked: root.sheet.distribute(false) }
                Item { Layout.fillWidth: true }
            }
            RowLayout {
                spacing: 0
                Repeater {
                    model: [["square.3.layers.3d.top.filled", "Bring to front", "front"], ["square.2.layers.3d.top.filled", "Bring forward", "forward"], ["square.2.layers.3d.bottom.filled", "Send backward", "backward"], ["square.3.layers.3d.bottom.filled", "Send to back", "back"]]
                    IconButton { required property var modelData; size: order.tool; symbol: modelData[0]; label: modelData[1]; onClicked: root.sheet.arrange(modelData[2]) }
                }
                Item { Layout.fillWidth: true }
            }
        }
        Hairline {}
        SwitchGroup {
            title: "Fill"; sheet: root.sheet; key: "fillOn"
            Segments { items: [{ value: "color", title: "Colour" }, { value: "gradient", title: "Gradient" }, { value: "media", title: "Media" }]; value: root.now.fillKind; onPicked: v => { if (v === "media") media.choose(); else root.sheet.set("fillKind", v) } }
            ColorLine { visible: root.now.fillKind === "color"; sheet: root.sheet; key: "fillColor"; label: "Fill colour" }
            GradientEditor { visible: root.now.fillKind === "gradient"; sheet: root.sheet; key: "fillGradient" }
            MediaFields { id: media; visible: root.now.fillKind === "media" && root.now.media !== undefined; sheet: root.sheet }
            Remark { visible: root.now.fillKind === "other"; text: "Filled with something this app does not show, such as a web page. It is kept as it is." }
            Remark { visible: root.now.fillKind === undefined; text: "The selected objects are filled in different ways." }
        }
        Hairline {}
        SwitchGroup {
            title: "Outline"; sheet: root.sheet; key: "outlineOn"
            RowLayout {
                spacing: DS.space.s
                SheetColor { label: "Outline colour"; sheet: root.sheet; key: "outlineColor" }
                NumberField { sheet: root.sheet; key: "outlineWidth"; caption: "Width"; from: 0; to: 500 }
            }
            SheetChoice { label: "Outline style"; sheet: root.sheet; key: "outlineStyle"; items: [[0, "Solid"], [1, "Dots"], [2, "Short dashes"], [3, "Long dashes"]] }
        }
        SwitchGroup { title: "Shadow"; sheet: root.sheet; key: "shadowOn"; ShadowEditor { sheet: root.sheet; key: "shadow" } }
        Hairline {}
        ColumnLayout {
            spacing: DS.space.s
            MoreGroup {
                title: "Shape"; summary: root.now.shapeTitle || "Several"
                ColumnLayout {
                    spacing: DS.space.m
                    MenuButton { Layout.fillWidth: true; implicitWidth: 72; label: "Shape"; text: root.now.shapeTitle || "Several shapes"; entries: () => root.sheet.menu("shapes"); onChosen: id => root.sheet.set("shape", id) }
                    Field { visible: root.kind === 11; title: "Corners"; SlimSlider { label: "Corner radius"; implicitWidth: 150; value: root.now.corners || 0; onMoved: root.sheet.set("corners", value) } }
                    NumberField { visible: root.kind === 7; sheet: root.sheet; key: "sides"; caption: "Sides"; from: 3; to: 24; decimals: 0 }
                    RowLayout {
                        visible: root.kind === 6; spacing: DS.space.s
                        NumberField { Layout.preferredWidth: 10; sheet: root.sheet; key: "points"; caption: "Points"; from: 3; to: 40; decimals: 0 }
                        NumberField { Layout.preferredWidth: 10; sheet: root.sheet; key: "depth"; factor: 100; caption: "Depth"; unit: "%"; from: 0; to: 98; decimals: 0 }
                    }
                    RowLayout {
                        visible: root.kind === 9 || root.kind === 10; spacing: DS.space.s
                        NumberField { Layout.preferredWidth: 10; sheet: root.sheet; key: "head"; factor: 100; caption: "Head"; unit: "%"; from: 2; to: 98; decimals: 0 }
                        NumberField { Layout.preferredWidth: 10; sheet: root.sheet; key: "shaft"; factor: 100; caption: "Shaft"; unit: "%"; from: 2; to: 100; decimals: 0 }
                    }
                    RowLayout {
                        visible: root.isOne; spacing: DS.space.s
                        DSButton { kind: "outline"; text: root.now.editsPoints ? "Finish points" : "Edit points"; onClicked: root.sheet.set("editsPoints", !root.now.editsPoints) }
                        Item { Layout.fillWidth: true }
                        Check { visible: root.kind === 8; Layout.fillWidth: false; sheet: root.sheet; key: "closed"; text: "Closed" }
                    }
                    Remark { visible: root.now.editsPoints === true; text: "Double-click the outline to add a point, a point to bend it." }
                }
            }
            MoreGroup {
                title: "Soft edge"; summary: root.now.softSummary || ""
                SwitchGroup {
                    title: "Blur the edge"; sheet: root.sheet; key: "softOn"
                    SheetChoice { label: "Where"; sheet: root.sheet; key: "softStyle"; items: [[0, "Inside the edge"], [1, "Across the edge"], [2, "Outside the edge"]] }
                    Field { title: "Strength"; SlimSlider { label: "Strength"; implicitWidth: 150; value: root.now.softness || 0; onMoved: root.sheet.set("softness", value) } }
                }
            }
            MoreGroup { title: "Visibility"; summary: root.now.visibilitySummary || ""; VisibilityFields { sheet: root.sheet } }
        }
    }
}
