#include "Lanes.h"
#include "Render/LiveValues.h"
#include <cmath>

namespace amvon {

void TransportLane::set(const State &s)
{
    const State old = std::exchange(now, s);
    const bool item = old.item != s.item, state = old.duration != s.duration || old.end != s.end || old.phase != s.phase || old.problem != s.problem || old.back != s.back;
    if (item) emit itemChanged();
    if (state) emit stateChanged();
    if (item || state || old.position != s.position) {
        emit positionChanged();
        const auto n = nextMarker();
        const QString name = n ? n->name.isEmpty() ? times::left(n->time) : n->name : QString();
        if (name != marker) { marker = name; emit markerChanged(); }
    }
}
std::optional<MediaMarker> TransportLane::nextMarker() const
{
    std::optional<MediaMarker> r;
    if (now.item) for (const auto &m : now.item->settings().markers) if (m.time > now.position + 0.05 && (!r || m.time < r->time)) r = m;
    return r;
}
QList<qreal> TransportLane::markers() const { QList<qreal> r; if (now.item) for (const auto &m : now.item->settings().markers) r.append(m.time); return r; }

QString times::left(std::optional<double> s) { return s ? LiveValues::duration(std::max(0.0, *s)) : QStringLiteral("–:––"); }
QString times::passed(double s) { return left(std::floor(std::max(0.0, s + 0.001))); }
QString times::exact(double s) { const double t = std::max(0.0, s); const int m = int(t) / 60; return QStringLiteral("%1:%2").arg(m).arg(t - m * 60, 5, 'f', 2, u'0'); }
std::optional<double> times::read(const QString &typed)
{
    const auto parts = QString(typed).replace(u',', u'.').split(u':');
    if (parts.size() > 3) return std::nullopt;
    double r = 0;
    for (const auto &p : parts) { bool ok = false; const double v = p.trimmed().toDouble(&ok); if (!ok || v < 0 || !std::isfinite(v)) return std::nullopt; r = r * 60 + v; }
    return r;
}

} // namespace amvon
