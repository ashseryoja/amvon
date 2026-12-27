import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// Something that needs attention, in one line or two.
RowLayout {
    property string symbol: "exclamationmark.triangle"
    property alias text: words.text
    Layout.fillWidth: true
    spacing: DS.space.s
    Symbol { Layout.alignment: Qt.AlignTop; name: parent.symbol; size: 14; color: DS.warn }
    Text { id: words; Layout.fillWidth: true; font: DS.small; color: DS.warn; wrapMode: Text.Wrap }
}
