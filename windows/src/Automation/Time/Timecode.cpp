#include "Timecode.h"
#include <algorithm>
#include <cmath>

namespace amvon {

using Rate = Timecode::Rate;

const QList<Rate> &Timecode::rates()
{
    static const QList<Rate> all{Rate::Film23976, Rate::Film24, Rate::Pal25, Rate::NtscDrop, Rate::Ntsc2997, Rate::Video30};
    return all;
}
int Timecode::framesOf(Rate r) { return r == Rate::Film23976 || r == Rate::Film24 ? 24 : r == Rate::Pal25 ? 25 : 30; }
double Timecode::perSecond(Rate r)
{
    switch (r) {
    case Rate::Film23976: return 24000 / 1001.0;
    case Rate::Film24: return 24;
    case Rate::Pal25: return 25;
    case Rate::NtscDrop: case Rate::Ntsc2997: return 30000 / 1001.0;
    case Rate::Video30: break;
    }
    return 30;
}
QString Timecode::title(Rate r)
{
    switch (r) {
    case Rate::Film23976: return QStringLiteral("23.976");
    case Rate::Film24: return QStringLiteral("24");
    case Rate::Pal25: return QStringLiteral("25");
    case Rate::NtscDrop: return QStringLiteral("29.97 drop frame");
    case Rate::Ntsc2997: return QStringLiteral("29.97");
    case Rate::Video30: break;
    }
    return QStringLiteral("30");
}
qint64 Timecode::count() const
{
    const qint64 m = hours * 60 + minutes, all = (m * 60 + seconds) * framesOf(rate) + frames;
    return rate == Rate::NtscDrop ? all - 2 * (m - m / 10) : all;
}
Timecode Timecode::fromCount(qint64 c, Rate r)
{
    const int f = framesOf(r);
    qint64 n = std::max<qint64>(0, c) % (r == Rate::NtscDrop ? 2589408 : 86400 * f);
    if (r == Rate::NtscDrop) { const qint64 d = n / 17982, m = n % 17982; n += 18 * d + (m < 2 ? 0 : 2 * ((m - 2) / 1798)); }
    Timecode t;
    t.hours = int(n / f / 3600);
    t.minutes = int(n / f / 60 % 60);
    t.seconds = int(n / f % 60);
    t.frames = int(n % f);
    t.rate = r;
    return t;
}
Timecode Timecode::fromTime(double seconds, Rate r) { return fromCount(qint64(std::floor(seconds * perSecond(r) + 1e-6)), r); }
bool Timecode::isValid() const { return hours >= 0 && hours < 24 && minutes >= 0 && minutes < 60 && seconds >= 0 && seconds < 60 && frames >= 0 && frames < framesOf(rate); }
QString Timecode::text() const
{
    const auto two = [](int n) { return QStringLiteral("%1").arg(n, 2, 10, QLatin1Char('0')); };
    return two(hours) + u':' + two(minutes) + u':' + two(seconds) + (rate == Rate::NtscDrop ? u';' : u':') + two(frames);
}
std::optional<Timecode> Timecode::parse(const QString &text, Rate r)
{
    QString s = text.trimmed();
    s.replace(u';', u':').replace(u'.', u':');
    QList<int> v;
    for (const auto &p : s.split(u':', Qt::SkipEmptyParts)) {
        bool ok = false;
        const int n = p.toInt(&ok);
        if (!ok || n < 0) return std::nullopt;
        v.append(n);
    }
    Timecode t;
    t.rate = r;
    switch (v.size()) {
    case 4: t.frames = v[3]; [[fallthrough]];
    case 3: t.hours = v[0]; t.minutes = v[1]; t.seconds = v[2]; break;
    case 2: t.minutes = v[0]; t.seconds = v[1]; break;
    case 1:
        if (v[0] >= 86400) return std::nullopt;
        t.hours = v[0] / 3600; t.minutes = v[0] / 60 % 60; t.seconds = v[0] % 60;
        break;
    default: return std::nullopt;
    }
    return t.isValid() ? std::optional(t) : std::nullopt;
}

QList<LtcDecoder::Frame> LtcDecoder::read(const float *samples, qsizetype count)
{
    QList<Frame> out;
    for (qsizetype i = 0; i < count; ++i) {
        const float x = samples[i];
        ++position;
        ++since;
        peak = std::max(std::abs(x), peak * 0.9998f);
        const float level = std::max(0.002f, peak * 0.15f); // crossings smaller than this are noise
        if (high ? x < -level : x > level) {
            high = !high;
            if (const auto f = crossing(since)) out.append(*f);
            since = 0;
        }
    }
    return out;
}
std::optional<LtcDecoder::Frame> LtcDecoder::crossing(double d)
{
    if (d > bit * 1.6 || d < bit * 0.3) {
        half = false;
        bits = 0;
        if (d > bit * 1.6) bit = sampleRate / 2200;
        return std::nullopt;
    }
    if (d < bit * 0.75) {
        bit += (d * 2 - bit) * 0.05;
        if (!half) { half = true; return std::nullopt; }
        half = false;
        return push(1);
    }
    bit += (d - bit) * 0.05;
    if (half) { half = false; bits = 0; return std::nullopt; } // out of step by half a bit: this crossing starts a new one
    return push(0);
}
std::optional<LtcDecoder::Frame> LtcDecoder::push(int b)
{
    // 80 bits, oldest first: 64 of data, then 16 of sync.
    low = low >> 1 | std::uint64_t(sync >> 15) << 63;
    sync = std::uint16_t(sync << 1 | b);
    ++bits;
    if (sync != 0x3ffd) return std::nullopt;
    const bool isWhole = bits >= 80;
    const auto before = lastEnd;
    bits = 0;
    lastEnd = position;
    if (!isWhole) return std::nullopt;
    const auto n = [this](int at, int width) { return int(low >> at & ((std::uint64_t(1) << width) - 1)); };
    if (before) {
        const double l = double(position - *before);
        length = length && std::abs(l - *length) < *length * 0.1 ? *length + (l - *length) * 0.1 : l;
    }
    std::optional<Rate> r = rate;
    if (!r && n(10, 1) == 1) r = Rate::NtscDrop;
    if (!r && length) { const double nominal = sampleRate / *length; r = nominal < 24.5 ? Rate::Film24 : nominal < 27 ? Rate::Pal25 : Rate::Video30; }
    if (!r || n(0, 4) > 9 || n(16, 4) > 9 || n(32, 4) > 9 || n(48, 4) > 9) return std::nullopt;
    Timecode t;
    t.hours = n(56, 2) * 10 + n(48, 4);
    t.minutes = n(40, 3) * 10 + n(32, 4);
    t.seconds = n(24, 3) * 10 + n(16, 4);
    t.frames = n(8, 2) * 10 + n(0, 4);
    t.rate = *r;
    if (!t.isValid()) return std::nullopt;
    return Frame{t, position};
}

std::optional<MtcDecoder::Time> MtcDecoder::read(const MidiMessage &m)
{
    static constexpr Rate rates[] = {Rate::Film24, Rate::Pal25, Rate::NtscDrop, Rate::Video30};
    const auto &b = m.bytes;
    const auto at = [&](int i) { return int(quint8(b[i])); };
    if (b.size() == 2 && at(0) == 0xf1) {
        const int i = at(1) >> 4 & 7;
        if (i != next) { next = 0; if (i != 0) return std::nullopt; }
        pieces[size_t(i)] = at(1) & 15;
        next = i + 1;
        if (i != 7) return std::nullopt;
        next = 0;
        Timecode t;
        t.hours = pieces[6] | (pieces[7] & 1) << 4;
        t.minutes = pieces[4] | pieces[5] << 4;
        t.seconds = pieces[2] | pieces[3] << 4;
        t.frames = pieces[0] | pieces[1] << 4;
        t.rate = rates[pieces[7] >> 1 & 3];
        if (!t.isValid()) return std::nullopt;
        return Time{Timecode::fromCount(t.count() + 2, t.rate), true}; // two frames passed while it was sent
    }
    if (b.size() == 10 && at(0) == 0xf0 && at(1) == 0x7f && at(3) == 1 && at(4) == 1) {
        next = 0;
        Timecode t;
        t.hours = at(5) & 31;
        t.minutes = at(6);
        t.seconds = at(7);
        t.frames = at(8);
        t.rate = rates[at(5) >> 5 & 3];
        if (!t.isValid()) return std::nullopt;
        return Time{t, false};
    }
    return std::nullopt;
}

} // namespace amvon
