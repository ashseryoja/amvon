#include "Xml.h"
#include <QRegularExpression>
#include <QStringDecoder>
#include <QXmlStreamReader>

using namespace Qt::StringLiterals;

namespace amvon {

const XmlNode *XmlNode::first(QStringView n) const { for (const auto &c : children) if (c->name == n) return c.get(); return nullptr; }
QList<const XmlNode *> XmlNode::all(QStringView n) const { QList<const XmlNode *> out; for (const auto &c : children) if (c->name == n) out.append(c.get()); return out; }
const XmlNode *XmlNode::at(std::initializer_list<QStringView> path) const { const XmlNode *n = this; for (const auto &p : path) { if (!n) break; n = n->first(p); } return n; }

namespace {
/// Looks in the encodings XML may use. The declaration can be hidden behind a long comment, so the whole file is searched.
bool definesEntities(const QByteArray &d)
{
    const QByteArray mark("<!ENTITY");
    QByteArray little, big;
    for (const char c : mark) { little.append(c).append('\0'); big.append('\0').append(c); }
    return d.contains(mark) || d.contains(little) || d.contains(big);
}
template<class Start, class End, class Text> void walk(const QByteArray &data, Start start, End end, Text text)
{
    if (definesEntities(data)) throw Failure(Failure::Kind::XmlEntities);
    // Old Windows programs name a code page Qt may not know.
    static const QRegularExpression declared(u"^\\s*<\\?xml[^>]*encoding=[\"'](?:windows-|cp|ibm)(1251|1252|866)[\"']"_s, QRegularExpression::CaseInsensitiveOption);
    const auto page = declared.match(QString::fromLatin1(data.first(qMin<qsizetype>(data.size(), 200))));
    QXmlStreamReader x;
    if (page.hasMatch()) x.addData(decodePage(data, page.captured(1).toInt())); else x.addData(data);
    x.setNamespaceProcessing(false);
    int depth = 0, count = 0;
    bool any = false;
    while (!x.atEnd()) {
        switch (x.readNext()) {
        case QXmlStreamReader::StartElement:
            any = true;
            if (++depth > 200 || ++count > 2000000) throw Failure(Failure::Kind::XmlDamaged);
            start(x);
            break;
        case QXmlStreamReader::EndElement: --depth; end(x); break;
        case QXmlStreamReader::Characters: text(x.text().toString()); break;
        default: break;
        }
    }
    if (x.hasError() || !any) throw Failure(Failure::Kind::XmlDamaged);
}
QString local(QStringView qualified) { const auto i = qualified.indexOf(u':'); return (i < 0 ? qualified : qualified.mid(i + 1)).toString(); }
}

std::shared_ptr<const XmlNode> XmlNode::parse(const QByteArray &data)
{
    std::shared_ptr<XmlNode> root;
    QList<XmlNode *> stack;
    walk(data, [&](const QXmlStreamReader &x) {
        auto n = std::make_shared<XmlNode>();
        n->name = local(x.qualifiedName());
        for (const auto &a : x.attributes()) { const auto q = a.qualifiedName(); const QString k = q.startsWith(u"r:") ? q.toString() : local(q); if (!n->attributes.contains(k)) n->attributes.insert(k, a.value().toString()); }
        if (!stack.isEmpty()) stack.last()->children.append(n); else if (!root) root = n;
        stack.append(n.get());
    }, [&](const QXmlStreamReader &) { if (!stack.isEmpty()) stack.removeLast(); }, [&](const QString &t) { if (!stack.isEmpty()) stack.last()->text += t; });
    if (!root) throw Failure(Failure::Kind::XmlDamaged);
    return root;
}
void XmlReader::run(const QByteArray &data)
{
    walk(data, [&](const QXmlStreamReader &x) {
        QHash<QString, QString> a;
        for (const auto &i : x.attributes()) a.insert(local(i.qualifiedName()), i.value().toString());
        start(local(x.qualifiedName()), a);
    }, [&](const QXmlStreamReader &x) { end(local(x.qualifiedName())); }, [&](const QString &t) { characters(t); });
}

// MARK: Text files
QString decodePage(const QByteArray &d, int page)
{
    // The upper halves of the code pages, from the published tables.
    static const QString dos = u"ÇüéâäàåçêëèïîìÄÅÉæÆôöòûùÿÖÜ¢£¥₧ƒáíóúñÑªº¿⌐¬½¼¡«»░▒▓│┤╡╢╖╕╣║╗╝╜╛┐└┴┬├─┼╞╟╚╔╩╦╠═╬╧╨╤╥╙╘╒╓╫╪┘┌█▄▌▐▀αßΓπΣσµτΦΘΩδ∞φε∩≡±≥≤⌠⌡÷≈°∙·√ⁿ²■\u00A0"_s;
    static const QString russianDos = u"АБВГДЕЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯабвгдежзийклмноп░▒▓│┤╡╢╖╕╣║╗╝╜╛┐└┴┬├─┼╞╟╚╔╩╦╠═╬╧╨╤╥╙╘╒╓╫╪┘┌█▄▌▐▀рстуфхцчшщъыьэюяЁёЄєЇїЎў°∙·√№¤■\u00A0"_s;
    static const QString russian = u"ЂЃ‚ѓ„…†‡€‰Љ‹ЊЌЋЏђ‘’“”•–—\uFFFD™љ›њќћџ\u00A0ЎўЈ¤Ґ¦§Ё©Є«¬\u00AD®Ї°±Ііґµ¶·ё№є»јЅѕї"_s;
    static const QString western = u"€\uFFFD‚ƒ„…†‡ˆ‰Š‹Œ\uFFFDŽ\uFFFD\uFFFD‘’“”•–—˜™š›œ\uFFFDžŸ"_s;
    QString out;
    out.reserve(d.size());
    for (const char b : d) {
        const uchar c = uchar(b);
        if (c < 0x80) out.append(QChar(c));
        else if (page == 437) out.append(dos[c - 0x80]);
        else if (page == 866) out.append(russianDos[c - 0x80]);
        else if (page == 1251) out.append(c >= 0xC0 ? QChar(0x410 + (c - 0xC0)) : russian[c - 0x80]);
        else out.append(c >= 0xA0 ? QChar(c) : western[c - 0x80]);
    }
    return out;
}
std::optional<QString> decodeText(const QByteArray &d)
{
    if (d.isEmpty()) return QString();
    auto strict = [](const QByteArray &x, QStringConverter::Encoding e) -> std::optional<QString> {
        QStringDecoder c(e);
        const QString s = c(x);
        return c.hasError() ? std::nullopt : std::optional(s);
    };
    if (d.startsWith("\xEF\xBB\xBF")) return strict(d, QStringConverter::Utf8);
    if (d.startsWith("\xFF\xFE")) return strict(d.mid(2), QStringConverter::Utf16LE);
    if (d.startsWith("\xFE\xFF")) return strict(d.mid(2), QStringConverter::Utf16BE);
    // Every other byte zero: UTF-16 without its mark. Such text is valid UTF-8 as well, so this comes first.
    const auto part = d.first(qMin<qsizetype>(d.size(), 4096));
    qsizetype even = 0, odd = 0;
    for (qsizetype i = 0; i < part.size(); ++i) if (part[i] == 0) (i % 2 ? odd : even)++;
    if (d.size() % 2 == 0 && part.size() >= 4 && even + odd > part.size() / 8) {
        if (odd > 4 * even) return strict(d, QStringConverter::Utf16LE);
        if (even > 4 * odd) return strict(d, QStringConverter::Utf16BE);
    }
    if (const auto s = strict(d, QStringConverter::Utf8)) return s;
    // Cyrillic or Armenian UTF-16 without its mark: nearly all letters share their upper byte.
    if (d.size() % 2 == 0) for (const int at : {1, 0}) {
        qsizetype high = 0;
        for (qsizetype i = at; i < part.size(); i += 2) if (const uchar c = uchar(part[i]); c == 0 || c == 4 || c == 5) ++high;
        if (high > part.size() / 2 * 9 / 10) return strict(d, at ? QStringConverter::Utf16LE : QStringConverter::Utf16BE);
    }
    // One byte per letter. Russian words are runs of letters from the upper half; in western languages they stand alone between plain ones.
    qsizetype upper = 0, inRuns = 0, plain = 0;
    for (qsizetype i = 0; i < d.size(); ++i) {
        const uchar c = uchar(d[i]);
        if (c == 0) return std::nullopt;
        const bool isUpper = c >= 0xC0 || c == 0xA8 || c == 0xB8, before = i > 0 && uchar(d[i - 1]) >= 0xC0, after = i + 1 < d.size() && uchar(d[i + 1]) >= 0xC0;
        if (isUpper) { ++upper; if (before || after) ++inRuns; } else if ((c | 32) >= 'a' && (c | 32) <= 'z') ++plain;
    }
    return decodePage(d, upper > 0 && inRuns * 2 > upper && upper * 4 > plain ? 1251 : 1252);
}

} // namespace amvon
