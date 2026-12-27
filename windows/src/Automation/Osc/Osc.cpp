#include "Osc.h"
#include <QUrl>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace amvon {

namespace {

struct Reader {
    const QByteArray &b;
    qsizetype at = 0;
    std::optional<QString> string()
    {
        if (at >= b.size()) return std::nullopt;
        const auto end = b.indexOf('\0', at);
        if (end < 0) return std::nullopt;
        const auto next = (end / 4 + 1) * 4;
        const auto s = b.mid(at, end - at);
        if (next > b.size() || !s.isValidUtf8()) return std::nullopt;
        for (auto i = end; i < next; ++i) if (b[i]) return std::nullopt;
        at = next;
        return QString::fromUtf8(s);
    }
    std::optional<quint64> integer(int n)
    {
        if (at + n > b.size()) return std::nullopt;
        quint64 v = 0;
        for (int i = 0; i < n; ++i) v = v << 8 | quint8(b[at + i]);
        at += n;
        return v;
    }
};
const QByteArray bundle("#bundle\0", 8);

std::optional<QList<OscMessage>> read(const QByteArray &b, int depth)
{
    if (depth >= 4 || b.size() < 4 || b.size() % 4) return std::nullopt;
    Reader r{b};
    if (b.startsWith(bundle)) {
        if (b.size() < 16) return std::nullopt;
        r.at = 16; // the time tag is not used: a live show acts at once
        QList<OscMessage> out;
        while (r.at < b.size()) {
            const auto n = r.integer(4);
            if (!n || *n == 0 || *n > quint64(b.size() - r.at)) return std::nullopt;
            const auto inner = read(b.mid(r.at, qsizetype(*n)), depth + 1);
            if (!inner) return std::nullopt;
            out += *inner;
            r.at += qsizetype(*n);
        }
        return out;
    }
    OscMessage m;
    const auto address = r.string();
    if (!address || !address->startsWith(u'/')) return std::nullopt;
    m.address = *address;
    if (r.at >= b.size()) return QList{m}; // old senders leave the type list out
    const auto types = r.string();
    if (!types || !types->startsWith(u',')) return std::nullopt;
    for (const QChar t : QStringView(*types).mid(1)) {
        switch (t.unicode()) {
        case 'i': { const auto v = r.integer(4); if (!v) return std::nullopt; m.values.append(qint64(qint32(quint32(*v)))); break; }
        case 'h': { const auto v = r.integer(8); if (!v) return std::nullopt; m.values.append(qint64(*v)); break; }
        case 'f': { const auto v = r.integer(4); if (!v) return std::nullopt; const quint32 bits = quint32(*v); float f; std::memcpy(&f, &bits, 4); m.values.append(double(f)); break; }
        case 'd': { const auto v = r.integer(8); if (!v) return std::nullopt; double f; std::memcpy(&f, &*v, 8); m.values.append(f); break; }
        case 's': case 'S': { const auto v = r.string(); if (!v) return std::nullopt; m.values.append(*v); break; }
        case 'T': m.values.append(true); break;
        case 'F': m.values.append(false); break;
        case 'N': case 'I': break;
        default: return std::nullopt;
        }
    }
    return QList{m};
}

std::optional<double> number(const std::optional<OscMessage::Value> &v)
{
    if (!v) return std::nullopt;
    if (const auto *i = std::get_if<qint64>(&*v)) return double(*i);
    if (const auto *f = std::get_if<double>(&*v)) return *f;
    if (const auto *b = std::get_if<bool>(&*v)) return *b ? 1 : 0;
    return std::nullopt;
}
std::optional<QString> word(const std::optional<OscMessage::Value> &v)
{
    const auto *s = v ? std::get_if<QString>(&*v) : nullptr;
    return s ? std::optional(*s) : std::nullopt;
}

} // namespace

std::optional<QList<OscMessage>> OscMessage::parse(const QByteArray &packet) { return packet.size() > maxPacket ? std::nullopt : read(packet, 0); }

QByteArray OscMessage::encoded() const
{
    const auto pad = [](const QString &s) { QByteArray u = s.toUtf8(); return u.append(4 - u.size() % 4, '\0'); };
    QString types = QStringLiteral(",");
    QByteArray body;
    const auto add = [&](quint32 v) { for (int i = 0; i < 4; ++i) body.append(char(v >> (24 - i * 8) & 255)); };
    for (const auto &v : values) {
        if (const auto *i = std::get_if<qint64>(&v)) { types += u'i'; add(quint32(qint32(*i))); }
        else if (const auto *f = std::get_if<double>(&v)) { types += u'f'; const float x = float(*f); quint32 bits; std::memcpy(&bits, &x, 4); add(bits); }
        else if (const auto *s = std::get_if<QString>(&v)) { types += u's'; body += pad(*s); }
        else types += std::get<bool>(v) ? u'T' : u'F';
    }
    return pad(address) + pad(types) + body;
}

std::optional<QJsonObject> OscMessage::action() const
{
    auto p = address.split(u'/', Qt::SkipEmptyParts);
    if (p.size() < 2 || p.takeFirst() != QStringLiteral("amvon")) return std::nullopt;
    for (auto &x : p) x = QUrl::fromPercentEncoding(x.toUtf8());
    auto first = values.isEmpty() ? std::nullopt : std::optional(values.first());
    const bool isPress = number(first) != 0.0;
    const auto rest = [&](qsizetype i) { return p.mid(i).join(u'/'); };
    /// A name may be the argument or the last part of the address.
    const auto named = [&](qsizetype i) { return p.size() > i ? std::optional(rest(i)) : word(first); };
    const QString what = p.first();
    const auto is = [&](const char *a) { return what == QLatin1StringView(a); };
    const auto K = [](const char *k) { return QString::fromLatin1(k); };

    if (is("slide")) {
        const auto n = number(first);
        if (!n) return std::nullopt;
        return QJsonObject{{K("action"), K("slideNumber")}, {K("number"), std::isfinite(*n) ? int(std::min(1e6, std::max(-1.0, *n))) : 0}};
    }
    if (is("record")) {
        const auto n = number(first);
        if (!n) return std::nullopt;
        return QJsonObject{{K("action"), K("record")}, {K("on"), *n != 0}};
    }
    if (is("prop")) {
        const auto n = named(1);
        const auto v = p.size() > 1 ? first : values.size() > 1 ? std::optional(values[1]) : std::nullopt;
        if (!n) return std::nullopt;
        QJsonObject o{{K("action"), K("prop")}, {K("name"), *n}};
        if (const auto x = number(v)) o.insert(K("on"), *x != 0);
        return o;
    }
    if (is("transport") && p.size() == 3 && (p[2] == K("seek") || p[2] == K("skip"))) {
        const auto n = number(first);
        if (!n || !std::isfinite(*n)) return std::nullopt;
        return QJsonObject{{K("action"), what}, {K("layer"), p[1]}, {K("do"), p[2]}, {K("seconds"), *n}};
    }
    if (!isPress) return std::nullopt;
    if (is("next") || is("previous")) return QJsonObject{{K("action"), what}};
    if (is("transport") && p.size() == 3) return QJsonObject{{K("action"), what}, {K("layer"), p[1]}, {K("do"), p[2]}};
    if (is("clear")) {
        const auto l = named(1);
        if (!l || *l == K("all")) return QJsonObject{{K("action"), K("clearAll")}};
        return QJsonObject{{K("action"), what}, {K("layer"), *l}};
    }
    if (is("timer")) {
        const auto n = p.size() > 1 ? named(2) : std::nullopt;
        if (!n) return std::nullopt;
        return QJsonObject{{K("action"), what}, {K("do"), p[1]}, {K("name"), *n}};
    }
    if (is("playlist") || is("macro") || is("look") || is("media") || is("audio")) {
        const auto n = named(1);
        if (!n) return std::nullopt;
        QJsonObject o{{K("action"), what}, {K("name"), *n}};
        if (is("playlist")) o.insert(K("press"), true);
        return o;
    }
    return std::nullopt;
}

} // namespace amvon
