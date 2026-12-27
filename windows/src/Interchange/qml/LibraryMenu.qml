import QtQuick
import Amvon.Design
import Amvon.Interchange

/// Where new presentations go.
DropMenu {
    symbol: "books.vertical"; text: Interchange.library; tip: "Library for the new presentation"
    menu: DSMenu { Repeater { model: Interchange.libraries; DSMenuItem { required property string modelData; text: modelData; checkable: true; checked: modelData === Interchange.library; onTriggered: Interchange.set("library", modelData) } } }
}
