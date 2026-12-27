#pragma once
#include "Render/RichText.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>

// Comparing with what the Mac app does. The files in golden/ are written by mac/run.

namespace amvon::tests {
inline QByteArray file(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
inline QJsonArray json(const ProColor &c) { return {c.r, c.g, c.b, c.a}; }
/// Neighbours that look the same here are one.
inline QJsonArray joined(const QJsonArray &runs)
{
    QJsonArray out;
    for (const auto &v : runs) {
        const auto r = v.toObject();
        if (!out.isEmpty()) { auto l = out.last().toObject(); auto a = l, b = r; a.remove("length"); b.remove("length"); if (a == b) { l["length"] = l["length"].toInt() + r["length"].toInt(); out.replace(out.size() - 1, l); continue; } }
        out.append(r);
    }
    return out;
}
inline QJsonObject dump(const RichText &t)
{
    QJsonArray runs;
    for (const auto &r : t.runs) {
        const auto &c = r.style.character;
        const auto &p = r.style.paragraph;
        QJsonObject o{{"length", r.length}, {"font", c.font}, {"size", c.size}, {"color", json(c.color)}};
        const auto put = [](QJsonObject &o, const char *k, double v) { if (v != 0) o.insert(QLatin1String(k), v); };
        put(o, "kern", c.kern); put(o, "baseline", c.baseline); put(o, "stroke", c.strokeWidth); put(o, "underline", c.underline); put(o, "strike", c.strike); put(o, "superscript", c.superscript);
        put(o, "caps", int(c.caps));
        if (c.fill) switch (c.fill->kind) {
            case TextFill::Kind::Gradient: o.insert("fill", QJsonArray{"gradient", c.fill->gradient.angle, c.fill->acrossSlide, int(c.fill->gradient.stops.size())}); break;
            case TextFill::Kind::CutOut: o.insert("fill", QJsonArray{"cutOut"}); break;
            case TextFill::Kind::Media: o.insert("fill", QJsonArray{"media", QString::fromLatin1(c.fill->data.toBase64())}); break;
            case TextFill::Kind::Other: o.insert("fill", QJsonArray{"other", QString::fromLatin1(c.fill->data.toBase64())}); break;
        }
        if (c.strokeColor) o.insert("strokeColor", json(*c.strokeColor));
        if (c.background) o.insert("background", json(*c.background));
        if (c.underlineColor) o.insert("underlineColor", json(*c.underlineColor));
        if (c.strikeColor) o.insert("strikeColor", json(*c.strikeColor));
        QJsonObject q{{"alignment", int(p.alignment)}};
        put(q, "first", p.firstIndent); put(q, "head", p.headIndent); put(q, "tail", p.tailIndent); put(q, "multiple", p.lineHeightMultiple); put(q, "least", p.minLineHeight); put(q, "most", p.maxLineHeight); put(q, "leading", p.lineSpacing); put(q, "after", p.spacing); put(q, "before", p.spacingBefore); put(q, "interval", p.tabInterval); put(q, "direction", p.direction);
        if (!p.tabs.isEmpty()) { QJsonArray a; for (const auto &x : p.tabs) a.append(QJsonArray{x.position, x.alignment}); q.insert("tabs", a); }
        if (p.list) q.insert("list", QJsonArray{p.list->format, p.list->start});
        o.insert("paragraph", q);
        runs.append(o);
    }
    return {{"text", t.text}, {"runs", joined(runs)}};
}
/// Where two values differ, or nothing. Numbers may be a little apart.
inline QString difference(const QJsonValue &a, const QJsonValue &b, const QString &at = {})
{
    if (a.isDouble() && b.isDouble()) return std::abs(a.toDouble() - b.toDouble()) <= 0.0045 ? QString() : at + QStringLiteral(": %1, not %2").arg(a.toDouble()).arg(b.toDouble());
    if (a.isArray() && b.isArray() && a.toArray().size() == b.toArray().size()) { for (int i = 0; i < a.toArray().size(); ++i) if (const auto d = difference(a.toArray()[i], b.toArray()[i], at + u'/' + QString::number(i)); !d.isEmpty()) return d; return {}; }
    if (a.isObject() && b.isObject()) {
        QStringList keys = a.toObject().keys() + b.toObject().keys();
        for (const auto &k : keys) if (const auto d = difference(a.toObject()[k], b.toObject()[k], at + u'/' + k); !d.isEmpty()) return d;
        return {};
    }
    return a == b ? QString() : at + QStringLiteral(": ") + QString::fromUtf8(QJsonDocument(QJsonArray{a, b}).toJson(QJsonDocument::Compact));
}
/// What the Mac app read, in our terms: a colour that is not set is black, no tabs and the usual ones are the same.
inline QJsonObject normal(QJsonObject o)
{
    QJsonArray runs;
    for (const auto &v : o["runs"].toArray()) {
        auto r = v.toObject();
        if (r["color"].isNull()) r["color"] = QJsonArray{0, 0, 0, 1};
        auto p = r["paragraph"].toObject();
        QJsonArray usual;
        for (int n = 1; n <= 12; ++n) usual.append(QJsonArray{28 * n, 0});
        if (p["tabs"].toArray().isEmpty() || p["tabs"].toArray() == usual) p.remove("tabs");
        p.remove("level");
        r["paragraph"] = p;
        runs.append(r);
    }
    o["runs"] = joined(runs);
    return o;
}
} // namespace amvon::tests
