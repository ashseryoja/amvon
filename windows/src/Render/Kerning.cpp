#include "Fontbook.h"
#include <algorithm>
#include <cmath>

// Fonts with all weights in one file keep the space between letters for one weight, and how much it changes for the others beside it
// (GPOS, GDEF, fvar and avar of OpenType). Qt shapes with the first alone; this adds the second.

namespace amvon::fontbook {
namespace {
struct Table {
    QByteArray d;
    bool has(qsizetype at, qsizetype n = 2) const { return at >= 0 && at + n <= d.size(); }
    int u16(qsizetype at) const { return has(at) ? int(quint8(d[at])) << 8 | int(quint8(d[at + 1])) : 0; }
    int s16(qsizetype at) const { return qint16(u16(at)); }
    qint64 u32(qsizetype at) const { return has(at, 4) ? qint64(u16(at)) << 16 | u16(at + 2) : 0; }
    double fixed(qsizetype at) const { return double(qint32(quint32(u32(at)))) / 65536; }
    double part(qsizetype at) const { return s16(at) / 16384.0; }
};
/// Where a glyph stands in a coverage table, or -1.
int covered(const Table &t, qsizetype at, int glyph)
{
    const int format = t.u16(at), n = t.u16(at + 2);
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        const int m = (lo + hi) / 2;
        if (format == 1) { const int g = t.u16(at + 4 + m * 2); if (g == glyph) return m; if (g < glyph) lo = m + 1; else hi = m - 1; }
        else { const auto r = at + 4 + m * 6; if (glyph < t.u16(r)) hi = m - 1; else if (glyph > t.u16(r + 2)) lo = m + 1; else return t.u16(r + 4) + glyph - t.u16(r); }
    }
    return -1;
}
int classOf(const Table &t, qsizetype at, int glyph)
{
    if (t.u16(at) == 1) { const int first = t.u16(at + 2), n = t.u16(at + 4); return glyph >= first && glyph < first + n ? t.u16(at + 6 + (glyph - first) * 2) : 0; }
    int lo = 0, hi = t.u16(at + 2) - 1;
    while (lo <= hi) { const int m = (lo + hi) / 2; const auto r = at + 4 + m * 6; if (glyph < t.u16(r)) hi = m - 1; else if (glyph > t.u16(r + 2)) lo = m + 1; else return t.u16(r + 4); }
    return 0;
}
int sizeOf(int format) { int n = 0; for (int b = 0; b < 8; ++b) n += format >> b & 1; return n * 2; }
}

struct Kerning::Tables {
    Table gpos, gdef;
    qsizetype store = 0;
    double em = 1000;
    QList<double> at;
    /// Lookups of the feature "kern", each with its pair tables.
    QList<QList<qsizetype>> lookups;

    double delta(qsizetype device) const
    {
        if (gpos.u16(device + 4) != 0x8000) return 0;
        const int outer = gpos.u16(device), inner = gpos.u16(device + 2);
        if (outer >= gdef.u16(store + 6)) return 0;
        const auto regions = store + gdef.u32(store + 2), data = store + gdef.u32(store + 8 + outer * 4);
        const int items = gdef.u16(data), words = gdef.u16(data + 2), count = gdef.u16(data + 4), axes = gdef.u16(regions);
        if (inner >= items || (words & 0x8000)) return 0;
        const auto row = data + 6 + count * 2 + qsizetype(inner) * (words + count);
        double sum = 0;
        for (int n = 0; n < count; ++n) {
            const double value = n < words ? gdef.s16(row + n * 2) : gdef.has(row + words * 2 + n - words, 1) ? double(qint8(gdef.d[row + words * 2 + n - words])) : 0;
            if (value == 0) continue;
            const auto region = regions + 4 + qsizetype(gdef.u16(data + 6 + n * 2)) * axes * 6;
            double part = 1;
            for (int a = 0; a < axes && part != 0; ++a) {
                const double from = gdef.part(region + a * 6), peak = gdef.part(region + a * 6 + 2), to = gdef.part(region + a * 6 + 4), x = at.value(a);
                if (peak == 0 || x == peak || from > peak || peak > to || (from < 0 && to > 0)) continue;
                part *= x <= from || x >= to ? 0 : x < peak ? (x - from) / (peak - from) : (to - x) / (to - peak);
            }
            sum += value * part;
        }
        return sum;
    }
    /// The first pair table that knows the pair decides, also when it asks for nothing.
    bool find(qsizetype t, int left, int right, double &out) const
    {
        const int place = covered(gpos, t + gpos.u16(t + 2), left);
        if (place < 0) return false;
        const int one = gpos.u16(t + 4), two = gpos.u16(t + 6), size = sizeOf(one) + sizeOf(two);
        const auto read = [&](qsizetype value) { if (one & 0x40) if (const int d = gpos.u16(value + sizeOf(one & 0x3F))) out += delta(t + d); };
        if (gpos.u16(t) == 1) {
            const auto set = t + gpos.u16(t + 10 + place * 2);
            int lo = 0, hi = gpos.u16(set) - 1;
            while (lo <= hi) { const int m = (lo + hi) / 2; const auto r = set + 2 + qsizetype(m) * (2 + size); const int g = gpos.u16(r); if (g == right) { read(r + 2); return true; } if (g < right) lo = m + 1; else hi = m - 1; }
            return false;
        }
        const int a = classOf(gpos, t + gpos.u16(t + 8), left), b = classOf(gpos, t + gpos.u16(t + 10), right), across = gpos.u16(t + 14);
        if (a >= gpos.u16(t + 12) || b >= across) return false;
        read(t + 16 + (qsizetype(a) * across + b) * size);
        return true;
    }
};
std::shared_ptr<const Kerning> Kerning::of(const QString &name)
{
    const auto d = drawn(name);
    if (d.coordinates.isEmpty()) return nullptr;
    const auto r = raw(name);
    auto o = std::make_shared<Tables>();
    o->gpos.d = r.fontTable("GPOS"); o->gdef.d = r.fontTable("GDEF");
    const Table axes{r.fontTable("fvar")}, bends{r.fontTable("avar")}, head{r.fontTable("head")};
    if (o->gpos.d.isEmpty() || o->gdef.u16(2) < 3 || !(o->store = o->gdef.u32(14))) return nullptr;
    if (const int em = head.u16(18)) o->em = em;
    // From the units of the font's axes to -1…1, then along its bends.
    qsizetype bend = 8;
    for (int n = 0; n < axes.u16(8); ++n) {
        const auto a = axes.u16(4) + qsizetype(n) * axes.u16(10);
        const double least = axes.fixed(a + 4), usual = axes.fixed(a + 8), most = axes.fixed(a + 12), v = qBound(least, d.coordinates.value(n, usual), most);
        double x = v < usual ? (usual > least ? (v - usual) / (usual - least) : 0) : most > usual ? (v - usual) / (most - usual) : 0;
        if (!bends.d.isEmpty()) {
            const int count = bends.u16(bend);
            for (int i = 1; i < count; ++i) {
                const auto p = bend + 2 + (i - 1) * 4;
                const double a0 = bends.part(p), b0 = bends.part(p + 2), a1 = bends.part(p + 4), b1 = bends.part(p + 6);
                if (x >= a0 && x <= a1) { x = a1 > a0 ? b0 + (b1 - b0) * (x - a0) / (a1 - a0) : b0; break; }
            }
            bend += 2 + count * 4;
        }
        o->at.append(x);
    }
    if (std::all_of(o->at.cbegin(), o->at.cend(), [](double x) { return x == 0; })) return nullptr;
    const auto &g = o->gpos;
    const auto features = g.u16(6), lookups = g.u16(8);
    QList<int> all;
    for (int n = 0; n < g.u16(features); ++n) {
        const auto f = features + 2 + n * 6;
        if (g.u32(f) != 0x6B65726E) continue;
        const auto t = features + g.u16(f + 4);
        for (int i = 0; i < g.u16(t + 2); ++i) if (const int l = g.u16(t + 4 + i * 2); !all.contains(l)) all.append(l);
    }
    std::sort(all.begin(), all.end());
    for (const int l : std::as_const(all)) {
        const auto t = lookups + g.u16(lookups + 2 + l * 2);
        QList<qsizetype> pairs;
        for (int i = 0; i < g.u16(t + 4); ++i) {
            auto s = qsizetype(t) + g.u16(t + 6 + i * 2);
            int kind = g.u16(t);
            if (kind == 9) { kind = g.u16(s + 2); s += g.u32(s + 4); }
            if (kind == 2) pairs.append(s);
        }
        if (!pairs.isEmpty()) o->lookups.append(pairs);
    }
    if (o->lookups.isEmpty()) return nullptr;
    auto k = std::make_shared<Kerning>();
    k->tables = o;
    return k;
}
double Kerning::between(quint32 left, quint32 right) const
{
    double sum = 0;
    for (const auto &l : tables->lookups) for (const auto t : l) if (tables->find(t, int(left), int(right), sum)) break;
    return sum * 1000 / tables->em;
}

} // namespace amvon::fontbook
