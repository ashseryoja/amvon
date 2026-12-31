import Amvon.Design
import Amvon.LiveTools

/// A length of time: 5:00, 1:30:00, 90s or 5m.
ValueBox {
    write: v => Tools.lengthText(v)
    read: s => Tools.parseLength(s)
    step: (v, by) => Math.max(0, v + by * (v >= 300 ? 60 : v >= 60 ? 10 : 1))
}
