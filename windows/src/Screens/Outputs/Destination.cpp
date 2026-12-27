#include "Destination.h"
#include <cmath>

namespace amvon {

const QList<SignalFormat::Rate> &SignalFormat::rates()
{
    static const QList<Rate> l{{"23.98", 24000, 1001}, {"24", 24, 1}, {"25", 25, 1}, {"29.97", 30000, 1001}, {"30", 30, 1}, {"50", 50, 1}, {"59.94", 60000, 1001}, {"60", 60, 1}};
    return l;
}
const QList<SignalFormat> &SignalFormat::all()
{
    static const QList<SignalFormat> l = [] {
        struct Sort { const char *name; double w, h; QStringList rates; };
        const QList<Sort> sorts{{"720p", 1280, 720, {QStringLiteral("50"), QStringLiteral("59.94"), QStringLiteral("60")}},
                                {"1080p", 1920, 1080, {QStringLiteral("25"), QStringLiteral("29.97"), QStringLiteral("30"), QStringLiteral("50"), QStringLiteral("59.94"), QStringLiteral("60")}},
                                {"4K", 3840, 2160, {QStringLiteral("25"), QStringLiteral("30"), QStringLiteral("50"), QStringLiteral("60")}}};
        QList<SignalFormat> r;
        for (const auto &s : sorts) for (const auto &x : rates()) if (s.rates.contains(QLatin1String(x.title))) r.append({QStringLiteral("%1, %2 fps").arg(QLatin1String(s.name), QLatin1String(x.title)), s.w, s.h, x.n, x.d});
        return r;
    }();
    return l;
}
SignalFormat SignalFormat::usual() { for (const auto &f : all()) if (f.width == 1920 && f.rateN == 60 && f.rateD == 1) return f; return {}; }
std::optional<SignalFormat> SignalFormat::of(const ProSize &size, const NDISignal &s) { for (const auto &f : all()) if (f.size() == size && f.rateN == s.rateN && f.rateD == s.rateD) return f; return std::nullopt; }
QString SignalFormat::rate(const NDISignal &s)
{
    for (const auto &r : rates()) if (r.n == s.rateN && r.d == s.rateD) return QLatin1String(r.title);
    return QString::number(std::round(s.rate() * 100) / 100);
}

QString title(DisplayPart p)
{
    switch (p) {
    case DisplayPart::Full: return QStringLiteral("Whole display");
    case DisplayPart::Halves: return QStringLiteral("2 × 1");
    case DisplayPart::Quarters: return QStringLiteral("2 × 2");
    case DisplayPart::Thirds: return QStringLiteral("3 × 1");
    case DisplayPart::Own: break;
    }
    return QStringLiteral("Own part");
}
QSize grid(DisplayPart p) { return p == DisplayPart::Halves ? QSize(2, 1) : p == DisplayPart::Quarters ? QSize(2, 2) : p == DisplayPart::Thirds ? QSize(3, 1) : QSize(1, 1); }
ProRect cell(DisplayPart p, int i) { const auto g = grid(p); const double w = 1.0 / g.width(), h = 1.0 / g.height(); return {i % g.width() * w, i / g.width() * h, w, h}; }
FoundPart partOf(const ProRect &f)
{
    for (const auto p : {DisplayPart::Full, DisplayPart::Halves, DisplayPart::Quarters, DisplayPart::Thirds})
        for (int i = 0; i < grid(p).width() * grid(p).height(); ++i) {
            const auto c = cell(p, i);
            if (qAbs(c.x - f.x) + qAbs(c.y - f.y) + qAbs(c.width - f.width) + qAbs(c.height - f.height) < 0.004) return {p, i};
        }
    return {};
}
QString text(const ProSize &s) { return QStringLiteral("%1 × %2").arg(qint64(std::llround(s.width))).arg(qint64(std::llround(s.height))); }

void send(ScreenSpec &s, int n, const Destination &d)
{
    if (n < 0 || n >= s.outputs.size()) return;
    auto &t = s.outputs[n];
    switch (d.kind) {
    case Destination::Kind::Display: assign(t, d.display); fit(s, n, d.display); return;
    case Destination::Kind::NDI: {
        auto signal = t.ndi.value_or(NDISignal());
        signal.rateN = d.format.rateN; signal.rateD = d.format.rateD;
        t.kind = {OutputTarget::Kind::Type::NDI, 0, d.name};
        t.displayUUID.reset(); t.ndi = signal;
        fill(s, d.format.size());
        return;
    }
    case Destination::Kind::Window: t.kind = {OutputTarget::Kind::Type::Window, 0, {}}; t.displayUUID.reset(); return;
    case Destination::Kind::Nowhere: t.kind = {}; t.displayUUID.reset();
    }
}
void fit(ScreenSpec &s, int n, const DisplayInfo &d)
{
    if (n < 0 || n >= s.outputs.size()) return;
    const auto f = s.outputs[n].frame;
    const ProSize one{std::round(d.pixels.width() * f.width), std::round(d.pixels.height() * f.height)};
    if (one.width >= 16 && one.height >= 16) fill(s, one);
}
QString title(const OutputTarget &t, const QList<DisplayInfo> &displays)
{
    switch (t.kind.type) {
    case OutputTarget::Kind::Type::None: break;
    case OutputTarget::Kind::Type::Window: return QStringLiteral("Window");
    case OutputTarget::Kind::Type::Display: { const auto d = displayOf(t, displays); return d ? d->name : QStringLiteral("%1 (not connected)").arg(t.kind.name); }
    case OutputTarget::Kind::Type::NDI: return QStringLiteral("NDI %1").arg(t.kind.name);
    case OutputTarget::Kind::Type::Syphon: return QStringLiteral("Syphon %1 (not available)").arg(t.kind.name);
    }
    return QStringLiteral("No output");
}

} // namespace amvon
