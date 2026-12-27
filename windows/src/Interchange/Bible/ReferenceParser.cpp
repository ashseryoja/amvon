#include "ReferenceParser.h"
#include <QRegularExpression>
#include <QSet>

using namespace Qt::StringLiterals;

namespace amvon {

static QRegularExpression re(const QString &p) { return QRegularExpression(p, QRegularExpression::UseUnicodePropertiesOption | QRegularExpression::CaseInsensitiveOption); }

bool references::isSingle(const QString &code)
{
    static const QSet<QString> one{u"OBA"_s, u"PHM"_s, u"2JN"_s, u"3JN"_s, u"JUD"_s, u"LJE"_s, u"MAN"_s, u"PS2"_s, u"SUS"_s, u"BEL"_s};
    return one.contains(code);
}
references::Result references::parse(const QString &text, const QList<BibleBook::Name> &names)
{
    static const QRegularExpression shape = re(u"^\\s*((?:[1-4]|I{1,3}(?=[\\s.]))?\\s*(?:[-‑]?\\s*(?:е|я|ая|ое|st|nd|rd|րդ|ին)(?=[\\s.]))?\\s*[.]?\\s*\\p{L}[\\p{L}\\p{M}\\s.'’()-]*?)[\\s.,]*(\\d[\\d\\s:.,;–—−‑-]*)?$"_s);
    Result out;
    QString book, name;
    for (const auto &part : text.split(u';')) {
        const QString p = part.trimmed();
        if (p.isEmpty()) continue;
        if (const auto m = shape.match(p); m.hasMatch()) {
            const QString typed = m.captured(1);
            const auto meant = BibleBook::find(typed, names);
            if (meant.code.isEmpty()) { out.suggestions = meant.candidates; return out; }
            book = meant.code;
            name = typed.trimmed();
            if (!m.hasCaptured(2)) { out.passages.append({book, {}}); out.names.append(name); out.suggestions = meant.candidates; continue; }
            const auto ranges = numbers(m.captured(2), isSingle(book));
            if (!ranges) return out;
            out.passages.append({book, *ranges});
            out.names.append(name);
        } else if (const auto ranges = book.isEmpty() ? std::nullopt : numbers(p, isSingle(book))) {
            if (!out.passages.isEmpty() && out.passages.last().book == book) out.passages.last().ranges += *ranges; else { out.passages.append({book, *ranges}); out.names.append(name); }
        } else return out;
    }
    return out;
}
std::optional<QList<Passage::Range>> references::numbers(const QString &s, bool single)
{
    static const QRegularExpression dashes = re(u"[–—−‑]"_s), around = re(u"\\s*([:.,-])\\s*"_s), dot = re(u"(\\d)\\.(\\d)"_s), space = re(u"^(\\d+)\\s+(\\d+)"_s), comma = re(u"^(\\d+),(\\d+)"_s);
    QString t = s;
    t.replace(dashes, u"-"_s).replace(around, u"\\1"_s);
    qsizetype a = 0, z = t.size();
    auto isEdge = [](QChar c) { return QStringView(u" .,:").contains(c); };
    while (a < z && isEdge(t[a])) ++a;
    while (z > a && isEdge(t[z - 1])) --z;
    t = t.mid(a, z - a).replace(dot, u"\\1:\\2"_s);
    if (!t.contains(u':')) {
        // “3 16” and “3, 16” are a chapter and a verse.
        t.replace(space, u"\\1:\\2"_s);
        if (!t.contains(u':') && !single) t.replace(comma, u"\\1:\\2"_s);
    }
    t.replace(u' ', u',');
    struct Point { std::optional<int> chapter; int number = 0; };
    auto read = [](const QString &x) -> std::optional<Point> {
        const auto parts = x.split(u':');
        if (parts.size() > 2) return std::nullopt;
        QList<int> n;
        for (const auto &p : parts) { bool ok = false; const int v = p.toInt(&ok); if (!ok || v < 0 || v > 999) return std::nullopt; n.append(v); }
        return n.size() == 2 ? Point{n[0], n[1]} : Point{std::nullopt, n[0]};
    };
    QList<Passage::Range> out;
    std::optional<int> chapter;
    if (single && !t.contains(u':')) chapter = 1;
    for (const auto &piece : t.split(u',', Qt::SkipEmptyParts)) {
        const auto ends = piece.split(u'-');
        if (ends.size() > 2) return std::nullopt;
        const auto from = read(ends[0]);
        if (!from) return std::nullopt;
        const bool open = ends.size() == 2 && ends[1].isEmpty(); // “3:16-” up to the end of the chapter
        const auto to = ends.size() == 2 && !open ? read(ends[1]) : std::nullopt;
        if (ends.size() == 2 && !open && !to) return std::nullopt;
        if (from->chapter) chapter = from->chapter;
        else if (!chapter) { // chapters only
            if (from->number < 1) return std::nullopt;
            if (to && to->chapter) { out.append(Passage::Range{{from->number, 0}, {*to->chapter, to->number}}); chapter = to->chapter; continue; }
            const int last = to ? to->number : from->number;
            if (last < from->number) return std::nullopt;
            out.append(Passage::Range{{from->number, 0}, {last, Passage::toEnd}});
            continue;
        }
        const VerseAddress x{*chapter, from->number}, y = open ? VerseAddress{*chapter, Passage::toEnd} : to ? VerseAddress{to->chapter.value_or(*chapter), to->number} : x;
        if (x.chapter < 1 || y < x) return std::nullopt;
        out.append(Passage::Range{x, y});
        chapter = y.chapter;
    }
    return out.isEmpty() ? std::nullopt : std::optional(out);
}

} // namespace amvon
