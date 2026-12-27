#pragma once
#include "Core/Models.h"
#include <QObject>
#include <QRectF>

namespace amvon {

/// A display connected to this computer.
struct DisplayInfo {
    quint32 id = 0;
    /// Stays the same after the display was unplugged. Nothing when the system does not tell.
    std::optional<QString> uuid;
    QString name;
    /// Position among all displays, in logical units, with the origin at the top left of the main one.
    QRectF frame;
    QSizeF pixels;
    double refresh = 0;
    bool isMain = false;
    ProSize size() const { return {pixels.width(), pixels.height()}; }
    /// "1920 × 1080, 60 Hz"
    QString summary() const;
    bool operator==(const DisplayInfo &) const = default;
};

/// The connected displays. Tests have their own.
class Displays : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    virtual QList<DisplayInfo> displays() const = 0;
signals:
    /// Sent after a display was connected, removed or rearranged, and after the computer woke up.
    void changed();
};

/// The connected display this output was assigned to. Identifiers can change after replugging, so the permanent one counts first and the name last.
std::optional<DisplayInfo> displayOf(const OutputTarget &t, const QList<DisplayInfo> &all);
void assign(OutputTarget &t, const DisplayInfo &d);
inline bool isNDI(const OutputTarget &t) { return t.kind.type == OutputTarget::Kind::Type::NDI; }
/// The background is left out and travels as a transparent part.
inline bool isSeeThrough(const OutputTarget &t) { return isNDI(t) && t.ndi && t.ndi->alpha != NDISignal::Alpha::None; }

} // namespace amvon
