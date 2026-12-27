#include "Displays.h"
#include <cmath>

namespace amvon {

QString DisplayInfo::summary() const
{
    const QString s = QStringLiteral("%1 × %2").arg(int(pixels.width())).arg(int(pixels.height()));
    return refresh > 0 ? s + QStringLiteral(", %1 Hz").arg(int(std::lround(refresh))) : s;
}
std::optional<DisplayInfo> displayOf(const OutputTarget &t, const QList<DisplayInfo> &all)
{
    if (t.kind.type != OutputTarget::Kind::Type::Display) return std::nullopt;
    if (t.displayUUID) for (const auto &d : all) if (d.uuid == t.displayUUID) return d;
    for (const auto &d : all) if (d.id == t.kind.display && d.name == t.kind.name) return d;
    std::optional<DisplayInfo> same;
    for (const auto &d : all) if (d.name == t.kind.name) { if (same) return std::nullopt; same = d; }
    return same;
}
void assign(OutputTarget &t, const DisplayInfo &d) { t.kind = {OutputTarget::Kind::Type::Display, d.id, d.name}; t.displayUUID = d.uuid; }

} // namespace amvon
