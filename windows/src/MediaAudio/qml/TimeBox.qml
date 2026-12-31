import QtQuick
import Amvon.Design
import Amvon.MediaAudio

/// A time that can be typed as seconds or as minutes and seconds.
ValueBox {
    small: true; implicitWidth: 74; horizontalAlignment: TextInput.AlignHCenter
    write: v => Media.exact(v)
    read: s => Media.read(s)
    step: (v, by) => Math.max(0, v + by)
}
