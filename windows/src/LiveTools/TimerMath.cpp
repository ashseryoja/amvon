#include "TimerMath.h"
#include <cmath>

namespace amvon {

QString title(TimerFormat f)
{
    switch (f) {
    case TimerFormat::Automatic: return QStringLiteral("5:00, hours when needed");
    case TimerFormat::Hours: return QStringLiteral("0:05:00");
    case TimerFormat::Minutes: return QStringLiteral("05:00, never hours");
    case TimerFormat::Seconds: return QStringLiteral("300, seconds only");
    case TimerFormat::HoursMinutes: return QStringLiteral("0:05, no seconds");
    case TimerFormat::Tenths: return QStringLiteral("5:00.0");
    }
    return {};
}
QJsonValue TimerStyle::toJson() const
{
    QJsonObject o{{"format", json::name(format)}, {"warnings", json::write(warnings)}};
    if (overrunColor) o.insert(QStringLiteral("overrunColor"), json::write(*overrunColor));
    return o;
}
// A format from a newer version becomes the usual one; what is not there was switched off.
bool TimerStyle::fromJson(const QJsonValue &j)
{
    if (!j.isObject()) return false;
    format = json::named<TimerFormat>(j["format"].toString()).value_or(TimerFormat::Automatic);
    warnings.clear();
    overrunColor.reset();
    const auto w = j["warnings"], c = j["overrunColor"];
    return (w.isNull() || w.isUndefined() || json::read(w, warnings)) && json::read(c, overrunColor);
}

namespace timing {

using Type = TimerSpec::Kind::Type;
static qint64 floorDivide(qint64 a, qint64 b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

std::optional<double> value(const TimerSpec &s, const TimerRun &r, double now, double uptime)
{
    const double passed = r.banked + (r.since ? qMax(0.0, uptime - *r.since) : 0);
    switch (s.kind.type) {
    case Type::Countdown: return s.kind.seconds + r.shift - passed;
    case Type::Elapsed: return s.kind.seconds + r.shift + passed;
    case Type::Until:
        if (r.phase == TimerRun::Phase::Running && r.target) return *r.target - now + r.shift;
        return r.held ? std::optional(*r.held + r.shift) : std::nullopt;
    }
    return std::nullopt;
}
std::optional<double> remaining(const TimerSpec &s, double v)
{
    if (s.kind.type != Type::Elapsed) return v;
    return s.kind.to && *s.kind.to > s.kind.seconds ? std::optional(*s.kind.to - v) : std::nullopt;
}
double target(double secondsFromMidnight, double now, bool allowsOverrun, const QTimeZone &zone)
{
    const int s = int(std::lround(secondsFromMidnight)) % 86400;
    if (allowsOverrun) if (const double last = lastTimeOfDay(s, now, zone); now - last < overrunWindow) return last;
    return nextTimeOfDay(s, now, zone);
}

static qint64 unit(TimerFormat f) { return f == TimerFormat::Tenths ? 100 : f == TimerFormat::HoursMinutes ? 60000 : 1000; }
static qint64 units(double v, TimerFormat f, bool down)
{
    const qint64 ms = std::llround(v * 1000), u = unit(f);
    return down ? -floorDivide(-ms, u) : floorDivide(ms, u);
}
double rounded(double v, bool tenths, bool down)
{
    const auto f = tenths ? TimerFormat::Tenths : TimerFormat::Automatic;
    return double(units(v, f, down) * unit(f)) / 1000;
}
QString text(double v, TimerFormat f, bool down)
{
    const qint64 n = units(v, f, down), a = qAbs(n);
    auto two = [](qint64 x) { return QString::number(x).rightJustified(2, u'0'); };
    auto clock = [&](qint64 s) { return s >= 3600 ? QString::number(s / 3600) + u':' + two(s / 60 % 60) + u':' + two(s % 60) : QString::number(s / 60) + u':' + two(s % 60); };
    QString t;
    switch (f) {
    case TimerFormat::Automatic: t = clock(a); break;
    case TimerFormat::Hours: t = QString::number(a / 3600) + u':' + two(a / 60 % 60) + u':' + two(a % 60); break;
    case TimerFormat::Minutes: t = two(a / 60) + u':' + two(a % 60); break;
    case TimerFormat::Seconds: t = QString::number(a); break;
    case TimerFormat::HoursMinutes: t = QString::number(a / 60) + u':' + two(a % 60); break;
    case TimerFormat::Tenths: t = clock(a / 10) + u'.' + QString::number(a % 10); break;
    }
    return n < 0 ? u'-' + t : t;
}
std::optional<ProColor> color(std::optional<double> remaining, const TimerStyle &style)
{
    if (!remaining) return std::nullopt;
    const double r = std::round(*remaining * 1000) / 1000;
    if (r < 0 && style.overrunColor) return style.overrunColor;
    const TimerStyle::Warning *best = nullptr;
    for (const auto &w : style.warnings) if (r <= w.seconds && (!best || w.seconds < best->seconds)) best = &w;
    return best ? std::optional(best->color) : std::nullopt;
}
double untilChange(double v, std::optional<double> remaining, const TimerStyle &style, bool down)
{
    const double u = double(unit(style.format)) / 1000, n = double(units(v, style.format, down));
    double next = down ? v - (n - 1) * u : (n + 1) * u - v;
    if (remaining) {
        auto at = [&](double t) { if (*remaining - t > 0.0005) next = qMin(next, *remaining - t); };
        for (const auto &w : style.warnings) at(w.seconds);
        at(0);
    }
    return qMax(next, 0.001);
}
QString summary(const TimerSpec &s)
{
    switch (s.kind.type) {
    case Type::Countdown: return QStringLiteral("Countdown from ") + lengths::text(s.kind.seconds);
    case Type::Until: return QStringLiteral("Until ") + timeOfDay::text(s.kind.seconds);
    case Type::Elapsed: break;
    }
    return QStringLiteral("Counts up") + (s.kind.seconds == 0 ? QString() : QStringLiteral(" from ") + lengths::text(s.kind.seconds)) + (s.kind.to ? QStringLiteral(" to ") + lengths::text(*s.kind.to) : QString());
}

} // namespace timing

static constexpr double longest = 359999;
std::optional<double> lengths::parse(const QString &typed)
{
    const QString s = typed.trimmed().toLower().replace(u',', u'.');
    if (s.isEmpty()) return std::nullopt;
    bool ok = false;
    double total = 0;
    if (s.contains(u'h') || s.contains(u'm') || s.contains(u's')) {
        QString digits;
        for (const QChar c : s) {
            if (c == u' ') continue;
            if (c.isDigit() || c == u'.') { digits.append(c); continue; }
            const double k = c == u'h' ? 3600 : c == u'm' ? 60 : c == u's' ? 1 : 0, n = digits.toDouble(&ok);
            if (!ok || k == 0) return std::nullopt;
            total += n * k;
            digits.clear();
        }
        return digits.isEmpty() && total <= longest ? std::optional(total) : std::nullopt;
    }
    const auto parts = s.split(u':');
    if (parts.size() > 3) return std::nullopt;
    for (const auto &p : parts) {
        const double n = p.toDouble(&ok);
        if (!ok || n < 0 || !std::isfinite(n)) return std::nullopt;
        total = total * 60 + n;
    }
    if (parts.size() == 1) total *= 60; // a bare number means minutes
    return total <= longest ? std::optional(total) : std::nullopt;
}
QString lengths::text(double seconds) { return timing::text(seconds, TimerFormat::Automatic, false); }

std::optional<double> timeOfDay::parse(const QString &typed)
{
    QString s = typed.trimmed().toLower().remove(u'.');
    int half = 0;
    if (s.endsWith(u"am")) half = 1; else if (s.endsWith(u"pm")) half = 2;
    if (half) s = s.chopped(2).trimmed();
    const auto parts = s.split(u':');
    if (parts.size() > 3) return std::nullopt;
    int n[3] = {0, 0, 0};
    for (qsizetype i = 0; i < parts.size(); ++i) { bool ok = false; n[i] = parts[i].toInt(&ok); if (!ok || n[i] < 0) return std::nullopt; }
    if (n[1] > 59 || n[2] > 59 || (half ? n[0] < 1 || n[0] > 12 : n[0] > 24)) return std::nullopt;
    if (half) n[0] = n[0] % 12 + (half == 2 ? 12 : 0);
    const int t = n[0] * 3600 + n[1] * 60 + n[2];
    return t <= 86400 ? std::optional(double(t % 86400)) : std::nullopt;
}
QString timeOfDay::text(double seconds)
{
    const int t = ((int(seconds) % 86400) + 86400) % 86400;
    auto two = [](int x) { return QString::number(x).rightJustified(2, u'0'); };
    return two(t / 3600) + u':' + two(t / 60 % 60) + (t % 60 ? u':' + two(t % 60) : QString());
}

} // namespace amvon
