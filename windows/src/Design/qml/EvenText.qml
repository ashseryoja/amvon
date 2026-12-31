import QtQuick

/// A centred text in lines of about the same length, at most `most` wide, so that no word is left alone on the last one.
Item {
    id: root
    property real most: 280
    property alias text: words.text
    property alias font: words.font
    property alias color: words.color
    property alias lineHeight: words.lineHeight
    property real even: most
    implicitWidth: even; implicitHeight: words.implicitHeight
    Text { id: words; anchors.fill: parent; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap }
    Text { id: probe; visible: false; text: words.text; font: words.font; wrapMode: Text.Wrap }
    /// The narrowest width that needs no more lines than `most` does.
    function balance() {
        if (most <= 0) return
        probe.width = most
        const lines = probe.lineCount
        let low = most / 2, high = lines < 2 ? Math.min(most, probe.contentWidth + 1) : most
        for (let i = 0; lines > 1 && i < 6 && high - low > 4; ++i) { const w = (low + high) / 2; probe.width = w; if (probe.lineCount > lines) low = w; else high = w }
        even = Math.ceil(high)
    }
    onMostChanged: balance()
    onTextChanged: balance()
    onFontChanged: balance()
    Component.onCompleted: balance()
}
