import QtQuick
import Amvon.Design

/// A name in a list. The pointer over it tells the whole of it where there is no room.
Text {
    id: root
    font: DS.body; color: DS.ink2; elide: Text.ElideRight
    HoverHandler { id: over }
    Loader { active: over.hovered && root.truncated; sourceComponent: Component { Tip { parent: root; text: root.text; shown: true } } }
}
