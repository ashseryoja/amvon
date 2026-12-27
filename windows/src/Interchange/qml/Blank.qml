import QtQuick
import Amvon.Interchange
/// Whatever has nothing on it: a click there ends gathering.
MouseArea { onClicked: Bible.gather(false) }
