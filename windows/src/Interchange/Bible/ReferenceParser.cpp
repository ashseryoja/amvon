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
// Said in small steps: the compiler of Visual Studio 2022 breaks down over lists in braces with optional values inside.
static void add(references::Result &to, const QString &book, const QList<Passage::Range> &ranges)
{
    Passage p;
    p.book = book;
    p.ranges = ranges;
    to.passages.append(p);
}
static Passage::Range range(int chapter, int verse, int toChapter, int toVerse)
{
    Passage::Range r;
    r.from.chapter = chapter; r.from.verse = verse;
    r.to.chapter = toChapter; r.to.verse = toVerse;
    return r;
}
namespace {
struct Point { std::optional<int> chapter; int number = 0; };
}
static std::optional<Point> point(const QString &x)
{
    const auto parts = x.split(u':');
    if (parts.size() > 2) return std::nullopt;
    QList<int> n;
    for (const auto &p : parts) { bool ok = false; const int v = p.toInt(&ok); if (!ok || v < 0 || v > 999) return std::nullopt; n.append(v); }
    Point r;
    if (n.size() == 2) r.chapter = n[0];
    r.number = n.last();
    return r;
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
            if (!m.hasCaptured(2)) { add(out, book, QList<Passage::Range>()); out.names.append(name); out.suggestions = meant.candidates; continue; }
            const auto ranges = numbers(m.captured(2), isSingle(book));
            if (!ranges) return out;
            add(out, book, *ranges);
            out.names.append(name);
        } else {
            if (book.isEmpty()) return out;
            const auto more = numbers(p, isSingle(book));
            if (!more) return out;
            if (!out.passages.isEmpty() && out.passages.last().book == book) out.passages.last().ranges += *more; else { add(out, book, *more); out.names.append(name); }
        }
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
    QList<Passage::Range> out;
    std::optional<int> chapter;
    if (single && !t.contains(u':')) chapter = 1;
    for (const auto &piece : t.split(u',', Qt::SkipEmptyParts)) {
        const auto ends = piece.split(u'-');
        if (ends.size() > 2) return std::nullopt;
        const std::optional<Point> from = point(ends[0]);
        if (!from) return std::nullopt;
        const bool open = ends.size() == 2 && ends[1].isEmpty(); // “3:16-” up to the end of the chapter
        std::optional<Point> to;
        if (ends.size() == 2 && !open) to = point(ends[1]);
        if (ends.size() == 2 && !open && !to) return std::nullopt;
        if (from->chapter) chapter = from->chapter;
        else if (!chapter) { // chapters only
            if (from->number < 1) return std::nullopt;
            if (to && to->chapter) { out.append(range(from->number, 0, *to->chapter, to->number)); chapter = to->chapter; continue; }
            const int last = to ? to->number : from->number;
            if (last < from->number) return std::nullopt;
            out.append(range(from->number, 0, last, Passage::toEnd));
            continue;
        }
        int toChapter = *chapter, toVerse = from->number;
        if (open) toVerse = Passage::toEnd;
        else if (to) { toChapter = to->chapter.value_or(*chapter); toVerse = to->number; }
        const Passage::Range r = range(*chapter, from->number, toChapter, toVerse);
        if (r.from.chapter < 1 || r.to < r.from) return std::nullopt;
        out.append(r);
        chapter = r.to.chapter;
    }
    if (out.isEmpty()) return std::nullopt;
    return out;
}

} // namespace amvon
