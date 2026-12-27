import QtQuick
import QtQuick.Layouts
import Amvon.Design

/// One line of advice: a quiet symbol, the words, and what to do about it.
RowLayout {
    id: root
    property string symbol: "exclamationmark.triangle"
    property string text
    /// warn, good or quiet
    property string tone: "warn"
    default property alias actions: row.data
    spacing: DS.space.m
    Layout.fillWidth: true
    Layout.minimumHeight: 24
    Accessible.role: Accessible.StaticText
    Accessible.name: text
    Symbol { Layout.alignment: Qt.AlignVCenter; name: root.symbol; size: 14; color: root.tone === "warn" ? DS.warn : root.tone === "good" ? DS.good : DS.ink3 }
    Text { Layout.fillWidth: true; text: root.text; font: DS.small; color: DS.ink2; wrapMode: Text.Wrap }
    RowLayout { id: row; spacing: DS.space.s }
}
