#include "Bible.h"
#include "BibleBooks.h"
#include "Interchange/Lyrics.h"
#include <QSet>

using namespace Qt::StringLiterals;

namespace amvon {

int Bible::verseCount() const { qsizetype n = 0; for (const auto &b : books) for (const auto &c : b.chapters) n += c.size(); return int(n); }
bool Bible::usesGreekPsalms() const { const auto *p = book(u"PSA"_s); const auto c = p ? p->chapter(9) : Chapter(); return !c.isEmpty() && c.last().last() > 30; }

QList<Bible::Found> Bible::verses(const Passage &p) const
{
    const auto *b = book(p.book);
    if (!b) return {};
    QList<Found> out;
    QSet<VerseAddress> seen;
    for (const auto &r : p.ranges) {
        if (r.from.chapter < 1 || r.from.chapter > r.to.chapter) continue;
        for (int c = r.from.chapter; c <= qMin(r.to.chapter, int(b->chapters.size())); ++c)
            for (const auto &v : b->chapter(c)) {
                const VerseAddress a{c, v.number};
                if (VerseAddress{c, v.last()} < r.from || r.to < a || seen.contains(a)) continue;
                seen.insert(a);
                out.append({a, v});
            }
    }
    return out;
}
QString Bible::title(const Passage &p) const
{
    const auto *b = book(p.book);
    const auto *k = BibleBook::byCode(p.book);
    return (b ? b->name : k ? k->name(language) : p.book) + u' ' + p.numbers();
}

QString Passage::numbers() const
{
    QString out;
    int chapter = 0;
    auto n = [](int x) { return QString::number(x); };
    for (const auto &r : ranges) {
        if (!out.isEmpty()) out += r.from.chapter == chapter && !r.isWhole() ? u", "_s : u"; "_s;
        if (r.isWhole()) { out += r.from.chapter == r.to.chapter ? n(r.from.chapter) : n(r.from.chapter) + u'–' + n(r.to.chapter); chapter = r.to.chapter; continue; }
        if (r.from.chapter != chapter) out += n(r.from.chapter) + u':';
        out += n(qMax(r.from.verse, 1));
        if (r.to.chapter != r.from.chapter) out += r.to.verse == toEnd ? u'–' + n(r.to.chapter) : u'–' + n(r.to.chapter) + u':' + n(r.to.verse);
        else if (r.to.verse == toEnd) out += u'–';
        else if (r.to.verse != r.from.verse) out += u'–' + n(r.to.verse);
        chapter = r.to.chapter;
    }
    return out;
}

// MARK: Psalms
namespace {
/// How many verses each psalm has in one tradition of numbering.
struct Count {
    QList<int> verses;
    bool isGreek = false;
    int operator[](int c) const { return verses.value(c - 1); }
};
Count count(const Bible &b)
{
    Count c;
    if (const auto *p = b.book(u"PSA"_s)) for (const auto &x : p->chapters) c.verses.append(x.isEmpty() ? 0 : x.last().last());
    c.isGreek = b.usesGreekPsalms();
    return c;
}
/// English Bibles, and those that number the same way.
const Count &english()
{
    static const Count c{{6, 12, 8, 8, 12, 10, 17, 9, 20, 18, 7, 8, 6, 7, 5, 11, 15, 50, 14, 9, 13, 31, 6, 10, 22, 12, 14, 9, 11, 12, 24, 11, 22, 22, 28, 12, 40, 22, 13, 17, 13, 11, 5, 26, 17, 11, 9, 14, 20, 23, 19, 9, 6, 7, 23, 13, 11, 11, 17, 12, 8, 12, 11, 10, 13, 20, 7, 35, 36, 5, 24, 20, 28, 23, 10,
        12, 20, 72, 13, 19, 16, 8, 18, 12, 13, 17, 7, 18, 52, 17, 16, 15, 5, 23, 11, 13, 12, 9, 9, 5, 8, 28, 22, 35, 45, 48, 43, 13, 31, 7, 10, 10, 9, 8, 18, 19, 2, 29, 176, 7, 8, 9, 4, 8, 5, 6, 5, 6, 8, 8, 3, 18, 3, 3, 21, 26, 9, 8, 24, 13, 10, 7, 12, 15, 21, 10, 20, 14, 9, 6}, false};
    return c;
}
/// The Russian Synodal Bible: Greek numbers, and titles counted as verses.
const Count &russian()
{
    static const Count c{{6, 12, 9, 9, 13, 11, 18, 10, 39, 7, 9, 6, 7, 5, 11, 15, 51, 15, 10, 14, 32, 6, 10, 22, 12, 14, 9, 11, 13, 25, 11, 22, 23, 28, 13, 40, 23, 14, 18, 14, 12, 5, 27, 18, 12, 10, 15, 21, 23, 21, 11, 7, 9, 24, 14, 12, 12, 18, 14, 9, 13, 12, 11, 14, 20, 8, 36, 37, 6, 24, 20, 28, 23, 11, 13,
        21, 72, 13, 20, 17, 8, 19, 13, 14, 17, 7, 19, 53, 17, 16, 16, 5, 23, 11, 13, 12, 9, 9, 5, 8, 29, 22, 35, 45, 48, 43, 14, 31, 7, 10, 10, 9, 26, 9, 10, 2, 29, 176, 7, 8, 9, 4, 8, 5, 6, 5, 6, 8, 8, 3, 18, 3, 3, 21, 26, 9, 8, 24, 14, 10, 8, 12, 15, 21, 10, 11, 9, 14, 9, 6}, true};
    return c;
}
VerseAddress mapped(const VerseAddress &a, const Count &from, const Count &to)
{
    /// Numbered titles shift the verses by one or two.
    auto shifted = [&](int c) { const int d = to[c] - from[a.chapter]; return VerseAddress{c, qMax(1, a.verse + (qAbs(d) <= 2 ? d : 0))}; };
    if (from.isGreek == to.isGreek) return shifted(a.chapter);
    const int c = a.chapter, v = a.verse;
    if (c <= 8 || c >= 148) return shifted(c);
    if (!from.isGreek) { // Hebrew numbers → Greek numbers
        switch (c) {
        case 9: return {9, v + qMax(0, to[9] - from[10] - from[9])};
        case 10: return {9, v + to[9] - from[10]};
        case 114: return {113, v};
        case 115: return {113, v + to[113] - from[115]};
        case 116: return v <= 9 ? VerseAddress{114, v} : VerseAddress{115, v - 9};
        case 147: return v <= 11 ? VerseAddress{146, v} : VerseAddress{147, v - 11};
        default: return shifted(c - 1);
        }
    }
    switch (c) { // Greek numbers → Hebrew numbers
    case 9: { const int start = from[9] - to[10]; return v > start ? VerseAddress{10, v - start} : VerseAddress{9, qMax(1, v - qMax(0, start - to[9]))}; }
    case 113: { const int start = from[113] - to[115]; return v > start ? VerseAddress{115, v - start} : VerseAddress{114, v}; }
    case 114: return {116, v};
    case 115: return {116, v + 9};
    case 146: return {147, v};
    case 147: return {147, v + 11};
    default: return shifted(c + 1);
    }
}
}
VerseAddress psalms::map(const VerseAddress &a, const Bible &from, const Bible &to) { return mapped(a, count(from), count(to)); }
std::optional<Passage> psalms::typed(const Passage &p, const QString &name, const Bible &b)
{
    using lyrics::Script;
    const Script s = lyrics::script(name);
    if (p.book != u"PSA" || s == Script::Other) return std::nullopt;
    const auto *own = b.book(p.book);
    if (s == lyrics::script(own ? own->name : QString())) return std::nullopt;
    const Count &from = s == Script::Cyrillic ? russian() : english();
    const Count to = count(b);
    if (from.isGreek == to.isGreek) return std::nullopt;
    Passage out{p.book, {}};
    for (const auto &r : p.ranges) {
        const int c = r.from.chapter, d = r.to.chapter;
        if (c < 1 || c > 150 || d < c || d > 150) { out.ranges.append(r); continue; }
        VerseAddress a = mapped({c, qMax(1, r.from.verse)}, from, to), z = qMax(a, mapped({d, qMin(r.to.verse, from[d])}, from, to));
        // A whole psalm stays whole, unless its neighbour is part of the same psalm here.
        if (r.from.verse <= 0 && (c == 1 || mapped({c - 1, from[c - 1]}, from, to).chapter != a.chapter)) a.verse = 0;
        if (r.to.verse == Passage::toEnd && (d == 150 || mapped({d + 1, 1}, from, to).chapter != z.chapter)) z.verse = Passage::toEnd;
        out.ranges.append({a, z});
    }
    return out == p ? std::nullopt : std::optional(out);
}

} // namespace amvon
