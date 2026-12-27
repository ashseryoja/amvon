#include "RichText.h"
#include <QReadWriteLock>

namespace amvon {

// MARK: Editing
TextStyle RichText::styleAt(int position) const
{
    int at = 0;
    for (const auto &r : runs) { if (position < at + r.length) return r.style; at += r.length; }
    return runs.isEmpty() ? TextStyle() : runs.last().style;
}
static void tidy(QList<RichText::Run> &runs)
{
    QList<RichText::Run> out;
    for (auto &r : runs) { if (r.length <= 0) continue; if (!out.isEmpty() && out.last().style == r.style) out.last().length += r.length; else out.append(r); }
    runs = out;
}
/// Makes sure a run starts at `position` and returns its index.
static int cut(QList<RichText::Run> &runs, int position)
{
    int at = 0;
    for (int i = 0; i < runs.size(); ++i) {
        if (at == position) return i;
        if (position < at + runs[i].length) { auto rest = runs[i]; rest.length = at + runs[i].length - position; runs[i].length = position - at; runs.insert(i + 1, rest); return i + 1; }
        at += runs[i].length;
    }
    return int(runs.size());
}
RichText RichText::mid(int from, int length) const
{
    from = qBound(0, from, this->length());
    if (length < 0 || from + length > this->length()) length = this->length() - from;
    RichText t;
    t.text = text.mid(from, length);
    auto all = runs;
    const int a = cut(all, from), b = cut(all, from + length);
    t.runs = all.mid(a, b - a);
    return t;
}
void RichText::replace(int from, int length, const RichText &with)
{
    from = qBound(0, from, this->length()); length = qBound(0, length, this->length() - from);
    const int a = cut(runs, from), b = cut(runs, from + length);
    runs.remove(a, b - a);
    for (int i = 0; i < with.runs.size(); ++i) runs.insert(a + i, with.runs[i]);
    text.replace(from, length, with.text);
    tidy(runs);
}
void RichText::replace(int from, int length, const QString &with) { replace(from, length, RichText(with, styleAt(from > 0 ? from - 1 : 0))); }
void RichText::apply(int from, int length, const std::function<void(TextStyle &)> &change)
{
    from = qBound(0, from, this->length()); length = qBound(0, length, this->length() - from);
    const int a = cut(runs, from), b = cut(runs, from + length);
    for (int i = a; i < b; ++i) change(runs[i].style);
    tidy(runs);
}
void RichText::each(int from, int length, const std::function<void(int, int, const TextStyle &)> &f) const
{
    int at = 0;
    const int end = from + length;
    for (const auto &r : runs) { const int a = qMax(at, from), b = qMin(at + r.length, end); if (b > a) f(a, b - a, r.style); at += r.length; if (at >= end) break; }
}
QList<std::pair<int, int>> RichText::paragraphs() const
{
    QList<std::pair<int, int>> out;
    int start = 0;
    for (int i = 0; i < text.size(); ++i) if (text[i] == u'\n' || text[i] == QChar::ParagraphSeparator) { out.append({start, i + 1 - start}); start = i + 1; }
    if (start < text.size()) out.append({start, int(text.size()) - start});
    return out;
}
RichText RichText::scaled(double k) const
{
    if (k == 1) return *this;
    RichText t = *this;
    for (auto &r : t.runs) {
        auto &c = r.style.character;
        auto &p = r.style.paragraph;
        c.size *= k; c.kern *= k; c.baseline *= k;
        p.minLineHeight *= k; p.maxLineHeight *= k; p.lineSpacing *= k; p.spacing *= k; p.spacingBefore *= k; p.headIndent *= k; p.firstIndent *= k; p.tailIndent *= k; p.tabInterval *= k;
        if (p.list) for (auto &tab : p.tabs) tab.position *= k;
    }
    return t;
}
double RichText::biggest() const { double m = 0; for (const auto &r : runs) m = qMax(m, r.style.character.size); return qMax(m, 1.0); }

// MARK: RTF
namespace {
struct Reader {
    const QByteArray &d;
    int i = 0;
    struct State { TextStyle style; int skip = 0, uc = 1; bool bold = false, italic = false; };
    QList<State> stack{State()};
    QMap<int, QString> fonts;
    QList<ProColor> colors;
    RichText out;
    int pending = 0;

    explicit Reader(const QByteArray &data) : d(data) { stack.last().style.character.color = ProColor::black(); stack.last().style.character.size = 12; stack.last().style.character.font = QStringLiteral("Helvetica"); }
    void add(const QString &t)
    {
        if (stack.last().skip) return;
        if (!out.runs.isEmpty() && out.runs.last().style == stack.last().style) { out.runs.last().length += int(t.size()); out.text += t; }
        else out.append(RichText(t, stack.last().style));
    }
    QByteArray group()
    {
        // From the backslash of a destination to the end of its group.
        int depth = 1;
        const int start = i;
        while (i < d.size() && depth) { if (d[i] == '\\') i += 2; else { if (d[i] == '{') ++depth; else if (d[i] == '}') --depth; if (depth) ++i; } }
        return d.mid(start, i - start);
    }
    void fontTable(const QByteArray &g)
    {
        static const QRegularExpression one(QStringLiteral("\\\\f(\\d+)((?:\\\\[a-z]+-?\\d*)*) ([^;\\\\{}]+);"));
        for (auto m = one.globalMatch(QString::fromLatin1(g)); m.hasNext();) { const auto x = m.next(); fonts.insert(x.captured(1).toInt(), x.captured(3).trimmed()); }
    }
    void colorTable(const QByteArray &g, bool expanded)
    {
        const auto parts = QString::fromLatin1(g).split(u';');
        static const QRegularExpression rgb(QStringLiteral("\\\\red(\\d+)\\\\green(\\d+)\\\\blue(\\d+)")), srgb(QStringLiteral("\\\\cssrgb((?:\\\\c-?\\d+)+)(?:\\\\alpha(\\d+))?|\\\\csgray\\\\c(\\d+)(?:\\\\alpha(\\d+))?|\\\\csgenericrgb((?:\\\\c-?\\d+)+)(?:\\\\alpha(\\d+))?"));
        for (int n = 0; n < parts.size(); ++n) {
            if (!expanded) { const auto m = rgb.match(parts[n]); if (n < parts.size() - 1) colors.append(m.hasMatch() ? ProColor(m.captured(1).toInt() / 255.0, m.captured(2).toInt() / 255.0, m.captured(3).toInt() / 255.0) : ProColor::black()); continue; }
            const auto m = srgb.match(parts[n]);
            if (!m.hasMatch() || n >= colors.size()) continue;
            const auto alpha = [&](int c) { return m.captured(c).isEmpty() ? 1.0 : m.captured(c).toInt() / 100000.0; };
            if (!m.captured(3).isEmpty()) { const double v = m.captured(3).toInt() / 100000.0; colors[n] = ProColor(v, v, v, alpha(4)); continue; }
            const auto c = (m.captured(1) + m.captured(5)).split(QStringLiteral("\\c"), Qt::SkipEmptyParts);
            if (c.size() == 3) colors[n] = ProColor(c[0].toInt() / 100000.0, c[1].toInt() / 100000.0, c[2].toInt() / 100000.0, m.captured(1).isEmpty() ? alpha(6) : alpha(2));
        }
    }
    void word(const QByteArray &w, bool has, int n)
    {
        auto &s = stack.last();
        auto &c = s.style.character;
        auto &p = s.style.paragraph;
        const bool on = !has || n;
        if (w == "fonttbl") { fontTable(group()); return; }
        if (w == "colortbl") { colors.clear(); colorTable(group(), false); return; }
        if (w == "expandedcolortbl") { colorTable(group(), true); return; }
        if (w == "stylesheet" || w == "info" || w == "pict" || w == "listtable" || w == "listoverridetable" || w == "header" || w == "footer" || w == "listtext") { group(); return; }
        if (w == "par" || w == "line") add(QStringLiteral("\n"));
        else if (w == "tab") add(QStringLiteral("\t"));
        else if (w == "emdash") add(QStringLiteral("—")); else if (w == "endash") add(QStringLiteral("–")); else if (w == "bullet") add(QStringLiteral("•"));
        else if (w == "lquote") add(QStringLiteral("‘")); else if (w == "rquote") add(QStringLiteral("’")); else if (w == "ldblquote") add(QStringLiteral("“")); else if (w == "rdblquote") add(QStringLiteral("”"));
        else if (w == "u") { add(QString(QChar(char16_t(n)))); pending = s.uc; }
        else if (w == "uc") s.uc = n;
        else if (w == "f") c.font = fonts.value(n, c.font);
        else if (w == "fs") c.size = n / 2.0;
        else if (w == "fsmilli") c.size = n / 1000.0;
        else if (w == "cf") c.color = colors.value(n, ProColor::black());
        else if (w == "b") s.bold = on; else if (w == "i") s.italic = on;
        else if (w == "ul") c.underline = on ? 1 : 0; else if (w == "ulnone") c.underline = 0; else if (w == "strike") c.strike = on ? 1 : 0;
        else if (w == "expndtw") c.kern = n / 20.0; else if (w == "kerning") {}
        else if (w == "strokewidth") c.strokeWidth = n / 20.0; else if (w == "strokec") c.strokeColor = colors.value(n, ProColor::black());
        else if (w == "qc") p.alignment = ProElement::Alignment::Center; else if (w == "ql") p.alignment = ProElement::Alignment::Left; else if (w == "qr") p.alignment = ProElement::Alignment::Right; else if (w == "qj") p.alignment = ProElement::Alignment::Justified;
        else if (w == "pard") p = ParagraphStyle();
        else if (w == "slmult") {} else if (w == "sl") {}
    }
    RichText read()
    {
        if (!d.startsWith("{\\rtf")) return {};
        while (i < d.size()) {
            const char ch = d[i++];
            if (ch == '{') { stack.append(stack.last()); if (d.mid(i, 2) == "\\*" && d.mid(i, 18) != "\\*\\expandedcolortb") { group(); } else if (d.mid(i, 2) == "\\*") i += 2; }
            else if (ch == '}') { if (stack.size() > 1) stack.removeLast(); }
            else if (ch == '\\') {
                if (i >= d.size()) break;
                const char n = d[i];
                if (n == '\\' || n == '{' || n == '}') { ++i; if (pending) --pending; else add(QString(QLatin1Char(n))); }
                else if (n == '\'') { const auto h = QByteArray::fromHex(d.mid(i + 1, 2)); i += 3; if (pending) --pending; else add(ansi(uchar(h.isEmpty() ? '?' : h[0]))); }
                else if (n == '~') { ++i; add(QString(QChar(0xA0))); }
                else if (n == '\n' || n == '\r') { ++i; add(QStringLiteral("\n")); }
                else if (n == '-' || n == '_' || n == '*') ++i;
                else {
                    QByteArray w, number;
                    while (i < d.size() && ((d[i] >= 'a' && d[i] <= 'z') || (d[i] >= 'A' && d[i] <= 'Z'))) w += d[i++];
                    while (i < d.size() && (d[i] == '-' || (d[i] >= '0' && d[i] <= '9'))) number += d[i++];
                    if (i < d.size() && d[i] == ' ') ++i;
                    word(w, !number.isEmpty(), number.toInt());
                }
            }
            else if (ch == '\n' || ch == '\r') {}
            else if (pending) --pending;
            else add(ansi(uchar(ch)));
        }
        return out;
    }
    static QString ansi(uchar c)
    {
        static const char16_t high[32] = {0x20AC, 0x81, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8D, 0x017D, 0x8F, 0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D, 0x017E, 0x0178};
        return QString(QChar(c >= 0x80 && c < 0xA0 ? high[c - 0x80] : char16_t(c)));
    }
};
}
RichText RichText::parse(const QByteArray &rtf)
{
    if (rtf.isEmpty()) return {};
    static QHash<QByteArray, RichText> cache;
    static QReadWriteLock lock;
    { QReadLocker l(&lock); if (const auto i = cache.constFind(rtf); i != cache.constEnd()) return *i; }
    const RichText t = Reader(rtf).read();
    QWriteLocker l(&lock);
    if (cache.size() > 4000) cache.clear();
    cache.insert(rtf, t);
    return t;
}
QByteArray RichText::rtf() const
{
    QStringList fonts;
    QList<ProColor> colors;
    QByteArray body;
    TextStyle last;
    bool first = true;
    each(0, length(), [&](int from, int n, const TextStyle &s) {
        const auto &c = s.character;
        if (!fonts.contains(c.font)) fonts.append(c.font);
        if (!colors.contains(c.color)) colors.append(c.color);
        if (first || s.paragraph != last.paragraph) body += "\\pard\\pardirnatural" + QByteArray(s.paragraph.alignment == ProElement::Alignment::Center ? "\\qc" : s.paragraph.alignment == ProElement::Alignment::Right ? "\\qr" : s.paragraph.alignment == ProElement::Alignment::Justified ? "\\qj" : "") + "\\partightenfactor0\n";
        body += "\\f" + QByteArray::number(fonts.indexOf(c.font)) + "\\fs" + QByteArray::number(qRound(c.size * 2)) + " \\cf" + QByteArray::number(colors.indexOf(c.color) + 1) + " ";
        for (const QChar ch : QStringView(text).mid(from, n)) {
            if (ch == u'\n') body += "\\\n"; else if (ch == u'\\' || ch == u'{' || ch == u'}') { body += '\\'; body += ch.toLatin1(); } else if (ch.unicode() < 128) body += ch.toLatin1(); else body += "\\uc0\\u" + QByteArray::number(ch.unicode()) + " ";
        }
        last = s; first = false;
    });
    QByteArray head = "{\\rtf1\\ansi\\ansicpg1252\\cocoartf2822\n{\\fonttbl";
    for (int i = 0; i < fonts.size(); ++i) head += "\\f" + QByteArray::number(i) + "\\fnil\\fcharset0 " + fonts[i].toLatin1() + ";";
    head += "}\n{\\colortbl;";
    QByteArray wide = "{\\*\\expandedcolortbl;";
    for (const auto &c : colors) {
        head += "\\red" + QByteArray::number(qRound(c.r * 255)) + "\\green" + QByteArray::number(qRound(c.g * 255)) + "\\blue" + QByteArray::number(qRound(c.b * 255)) + ";";
        wide += "\\cssrgb\\c" + QByteArray::number(qRound(c.r * 100000)) + "\\c" + QByteArray::number(qRound(c.g * 100000)) + "\\c" + QByteArray::number(qRound(c.b * 100000)) + (c.a < 1 ? "\\alpha" + QByteArray::number(qRound(c.a * 100000)) : QByteArray()) + ";";
    }
    return head + "}\n" + wide + "}\n" + body + "}";
}

// MARK: Objects. First version: Render's owner completes it from Text.swift.
QString RichText::plain(const ProElement &e) { return parse(e.rtf().value_or(QByteArray())).text; }
RichText RichText::styled(const ProElement &e) { return parse(e.rtf().value_or(QByteArray())); }
std::optional<TextFill> RichText::wholeFill(const ProElement &) { return std::nullopt; }
TextStyle RichText::baseStyle(const ProElement &e)
{
    const auto t = styled(e);
    if (!t.isEmpty()) return t.styleAt(0);
    TextStyle s;
    s.character.font = e.fontName().value_or(s.character.font); s.character.size = e.fontSize().value_or(80); s.character.color = e.textColor().value_or(ProColor::white());
    s.paragraph.alignment = e.alignment().value_or(ProElement::Alignment::Center);
    return s;
}
void RichText::store(ProElement &e, const std::optional<TextStyle> &emptyStyle) const
{
    e.setRtf(rtf());
    if (isEmpty() && !emptyStyle) return;
    const auto s = isEmpty() ? *emptyStyle : styleAt(0);
    e.setFontName(s.character.font); e.setFontSize(s.character.size); e.setTextColor(s.character.color); e.setAlignment(s.paragraph.alignment);
}
RichText RichText::display(const ProElement &e, const RichText *override)
{
    RichText t = override ? *override : styled(e);
    if (e.capitalization() == ProElement::Capitalization::AllCaps) t.text = t.text.toUpper();
    return t;
}
const QList<std::pair<QString, int>> &RichText::listFormats()
{
    static const QList<std::pair<QString, int>> l{{"{box}", 0}, {"{check}", 1}, {"{circle}", 2}, {"{diamond}", 3}, {"{disc}", 4}, {"{hyphen}", 5}, {"{square}", 6}, {"{decimal}", 7}, {"{lower-alpha}", 8}, {"{upper-alpha}", 9}, {"{lower-roman}", 10}, {"{upper-roman}", 11}};
    return l;
}

} // namespace amvon
