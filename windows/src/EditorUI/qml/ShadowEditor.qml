import QtQuick
import QtQuick.Layouts
import Amvon.Design

ColumnLayout {
    id: root
    property var sheet
    property string key
    readonly property var shadow: sheet.now[key] || ({})
    function change(c) { sheet.set(key, c) }
    Layout.fillWidth: true
    spacing: DS.space.s
    RowLayout {
        spacing: DS.space.s
        SheetColor { label: "Shadow colour"; withOpacity: false; color: root.shadow.color; onPicked: c => root.change({ color: c }) }
        NumberField { caption: "Opacity"; value: root.shadow.opacity * 100; unit: "%"; from: 0; to: 100; decimals: 0; onChanged: v => root.change({ opacity: v / 100 }) }
    }
    RowLayout {
        spacing: DS.space.s
        NumberField { Layout.preferredWidth: 10; caption: "Offset"; value: root.shadow.offset; from: 0; to: 200; onChanged: v => root.change({ offset: v }) }
        NumberField { Layout.preferredWidth: 10; caption: "Blur"; value: root.shadow.blur; from: 0; to: 200; onChanged: v => root.change({ blur: v }) }
    }
    NumberField { caption: "Angle"; value: root.shadow.angle; unit: "°"; from: 0; to: 360; decimals: 0; onChanged: v => root.change({ angle: v }) }
}
