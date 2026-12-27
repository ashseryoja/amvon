import QtQuick
import Amvon.Design

/// Opens beside its button, towards the canvas, so the inspector stays in sight.
Popover {
    x: anchor ? -width - DS.space.m : 0
    y: anchor ? Math.round((anchor.height - height) / 2) : 0
    padding: 0
}
