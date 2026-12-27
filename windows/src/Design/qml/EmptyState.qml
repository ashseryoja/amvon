import QtQuick
import QtQuick.Layouts

/// What to show when there is nothing yet: say what goes here and offer the first step.
Item {
    id: root
    property string symbol
    property string title
    property string hint
    default property alias actions: row.data
    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - 2 * DS.space.xl, 340)
        spacing: DS.space.m
        Symbol { Layout.alignment: Qt.AlignHCenter; name: root.symbol; size: 26; color: DS.ink3 }
        Text { Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; text: root.title; font: DS.display(15); color: DS.ink }
        Text { Layout.alignment: Qt.AlignHCenter; Layout.fillWidth: true; Layout.maximumWidth: 280; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; text: root.hint; font: DS.small; color: DS.ink3; lineHeight: 1.2 }
        RowLayout { id: row; Layout.alignment: Qt.AlignHCenter; Layout.topMargin: DS.space.xs; spacing: DS.space.m }
    }
}
