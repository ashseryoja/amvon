#include "BibleSearch.h"
#include "ArmenianLatin.h"
#include "ArmenianSpelling.h"
#include "Interchange/Lyrics.h"
#include <QStringMatcher>
#include <algorithm>
#include <array>

using namespace Qt::StringLiterals;

namespace amvon {

namespace {
using Table = std::array<char16_t, 0x10000>;
/// Worked out once for all letters: a whole Bible goes through here.
const Table &bases()
{
    static const std::unique_ptr<const Table> table = [] {
        auto t = std::make_unique<Table>();
        for (int i = 0; i < 0x10000; ++i) {
            QChar c{char16_t(i)};
            char16_t out = 0;
            if (c.isSurrogate()) out = c.unicode();
            else if (QStringView(u"'’\u00AD՛՜՞՚").contains(c) || c.category() == QChar::Mark_NonSpacing) out = 1;
            else {
                for (int n = 0; n < 4 && c.decompositionTag() == QChar::Canonical; ++n) c = c.decomposition().at(0);
                c = c.toLower();
                const auto k = c.category();
                if (c.isLetter() || k == QChar::Mark_SpacingCombining || k == QChar::Number_Letter || (c >= u'0' && c <= u'9')) out = c.unicode();
            }
            (*t)[size_t(i)] = out;
        }
        return t;
    }();
    return *table;
}
bool isQuote(QChar c) { return QStringView(u"\"“”„«»").contains(c); }
bool splits(QChar c) { return c.isSpace() || isQuote(c) || QStringView(u".,;:!?()-–—").contains(c); }
/// Every other part stood in quotes.
QStringList quoted(const QString &s)
{
    QStringList out{QString()};
    for (const QChar c : s) if (isQuote(c)) out.append(QString()); else out.last().append(c);
    return out;
}
QStringList pieces(const QString &s)
{
    QStringList out;
    QString w;
    for (const QChar c : s) if (splits(c)) { if (!w.isEmpty()) out.append(w); w.clear(); } else w.append(c);
    if (!w.isEmpty()) out.append(w);
    return out;
}
/// The words of a query that are written in Latin letters.
QList<QByteArray> latinWords(const QString &query)
{
    QList<QByteArray> out;
    for (const auto &w : pieces(query)) if (lyrics::script(w) == lyrics::Script::Latin) if (const auto t = latin::typed(w)) out.append(*t);
    return out;
}
/// What to look for: every word may be written in several ways, one of them has to be there.
QList<QStringList> terms(const QString &query)
{
    QList<QStringList> out;
    const auto parts = quoted(query);
    for (qsizetype i = 0; i < parts.size(); ++i) {
        if (i % 2) { if (const QString f = BibleSearch::fold(parts[i]).trimmed(); !f.isEmpty()) out.append({u' ' + f + u' '}); continue; }
        // Armenian words are looked for from their beginning, which may be spelled differently once the word goes on.
        for (const auto &w : parts[i].simplified().split(u' ', Qt::SkipEmptyParts)) {
            const auto f = BibleSearch::fold(w).split(u' ', Qt::SkipEmptyParts);
            QString letters;
            bool isMixed = false;
            for (const QChar c : w.toLower()) { if (armenian::isLetter(c)) letters += c; else if ((c >= u'0' && c <= u'9') || lyrics::script(QStringView(&c, 1)) == lyrics::Script::Latin) isMixed = true; }
            if (f.size() == 1 && !letters.isEmpty() && !isMixed) { QStringList all; for (const auto &b : armenian::beginnings(letters)) all.append(u' ' + b); out.append(all); }
            else for (const auto &x : f) out.append({u' ' + x});
        }
    }
    return out;
}
}

char16_t BibleSearch::base(QChar c) { return bases()[c.unicode()]; }
QString BibleSearch::fold(QStringView s)
{
    const Table &table = bases();
    QString out(u' '), word;
    out.reserve(s.size() + 2);
    bool isArmenian = false;
    auto close = [&] { if (word.isEmpty()) return; if (isArmenian) out += armenian::fold(word); else out += word; out += u' '; word.clear(); isArmenian = false; };
    for (const QChar c : s) {
        const char16_t b = table[c.unicode()];
        if (b > 1) { word += QChar(b); isArmenian = isArmenian || armenian::isLetter(QChar(b)); } else if (b == 0) close();
    }
    close();
    return out;
}

/// Every word of a text once, and which of them stand where.
struct BibleSearch::Words {
    QStringList spelled;
    QList<quint16> letters;
    QList<qsizetype> starts{0};
    QList<int> text;
    QList<qsizetype> verses;

    Words(const QString &all, const QList<Place> &places)
    {
        QHash<QStringView, int> known;
        text.reserve(all.size() / 6);
        for (qsizetype p = 0; p < places.size(); ++p) {
            verses.append(text.size());
            const qsizetype end = p + 1 < places.size() ? places[p + 1].start : all.size();
            for (const auto w : QStringView(all).mid(places[p].start, end - places[p].start).split(u' ', Qt::SkipEmptyParts)) {
                if (w == u"\n") continue;
                if (const auto k = known.constFind(w); k != known.constEnd()) { text.append(*k); continue; }
                known.insert(w, int(spelled.size()));
                text.append(int(spelled.size()));
                spelled.append(w.toString());
                letters += latin::letters(w);
                starts.append(letters.size());
            }
        }
        verses.append(text.size());
    }
    using Meant = QList<bool>;
    /// Which words of the text are meant by a typed one.
    Meant known(const QString &s, bool whole) const
    {
        Meant out(spelled.size(), false);
        const auto t = lyrics::script(s) == lyrics::Script::Latin ? latin::typed(s) : std::nullopt;
        if (!t) {
            QStringList f;
            if (whole) f.append(fold(s).trimmed()); else for (const auto &x : terms(s)) for (const auto &y : x) f.append(y.trimmed());
            for (qsizetype i = 0; i < spelled.size(); ++i) for (const auto &x : f) if (whole ? spelled[i] == x : spelled[i].startsWith(x)) { out[i] = true; break; }
            return out;
        }
        const QString plain = QString::fromLatin1(*t);
        for (const bool rare : {false, true}) {
            bool any = false;
            for (qsizetype i = 0; i < spelled.size(); ++i) {
                const std::span<const quint16> l(letters.constData() + starts[i], size_t(starts[i + 1] - starts[i]));
                if (latin::fit(*t, l, rare) >= (whole ? latin::Fit::Whole : latin::Fit::Begins) || (whole ? spelled[i] == plain : spelled[i].startsWith(plain))) any = out[i] = true;
            }
            if (any) return out;
        }
        return out;
    }
    /// The verses in which everything that was asked for stands. Quoted words have to follow each other.
    QList<qsizetype> find(const QString &query) const
    {
        QList<QList<Meant>> asked;
        const auto parts = quoted(query);
        for (qsizetype i = 0; i < parts.size(); ++i) {
            QList<Meant> meant;
            for (const auto &w : pieces(parts[i])) if (std::any_of(w.begin(), w.end(), [](QChar c) { return c.isLetterOrNumber(); })) meant.append(known(w, i % 2));
            if (i % 2) { if (!meant.isEmpty()) asked.append(meant); } else for (const auto &m : meant) asked.append({m});
        }
        QList<qsizetype> out;
        if (asked.isEmpty()) return out;
        for (qsizetype v = 0; v + 1 < verses.size(); ++v) {
            const qsizetype from = verses[v], to = verses[v + 1];
            bool all = true;
            for (const auto &t : asked) {
                bool any = false;
                for (qsizetype at = from; !any && at + t.size() <= to; ++at) {
                    any = true;
                    for (qsizetype k = 0; any && k < t.size(); ++k) any = t[k][text[at + k]];
                }
                if (!any) { all = false; break; }
            }
            if (all) out.append(v);
        }
        return out;
    }
};

BibleSearch::BibleSearch(const Bible &b) : bible(b)
{
    for (int i = 0; i < b.books.size(); ++i) {
        const auto &book = b.books[i];
        for (int c = 0; c < book.chapters.size(); ++c) for (int v = 0; v < book.chapters[c].size(); ++v) {
            const auto &x = book.chapters[c][v].text;
            places.append({i, c, v, text.size()});
            text += fold(x);
            text += u'\n';
            hasArmenian = hasArmenian || lyrics::script(x) == lyrics::Script::Armenian;
        }
    }
}
BibleSearch::~BibleSearch() = default;
/// The words of an Armenian text, for a query in Latin letters. Made when the first one comes.
const BibleSearch::Words &BibleSearch::index() const { std::call_once(once, [this] { words = std::make_unique<Words>(text, places); }); return *words; }
BibleSearch::Hit BibleSearch::hit(qsizetype p) const { const auto &x = places[p]; const auto &b = bible.books[x.book]; const auto &v = b.chapters[x.chapter][x.verse]; return {b.code, {x.chapter + 1, v.number}, v.text}; }

BibleSearch::Result BibleSearch::search(const QString &query, const QString &book, int limit, const std::function<bool()> &isCancelled) const
{
    Result out;
    int only = -1;
    if (!book.isEmpty()) { only = -2; for (int i = 0; i < bible.books.size(); ++i) if (bible.books[i].code == book) only = i; }
    auto take = [&](qsizetype p) { ++out.total; if (out.hits.size() < limit) out.hits.append(hit(p)); };
    if (hasArmenian && !latinWords(query).isEmpty()) {
        for (const auto p : index().find(query)) if (only == -1 || places[p].book == only) take(p);
        return out;
    }
    auto asked = terms(query);
    std::stable_sort(asked.begin(), asked.end(), [](const QStringList &a, const QStringList &b) { return a[0].size() > b[0].size(); });
    if (asked.isEmpty() || asked[0][0].toUtf8().size() <= 2) return out; // one Latin letter says nothing
    QList<QList<QStringMatcher>> matchers;
    for (const auto &t : asked) { QList<QStringMatcher> m; for (const auto &x : t) m.append(QStringMatcher(x)); matchers.append(m); }
    for (qsizetype p = 0; p < places.size(); ++p) {
        if ((p & 1023) == 0 && isCancelled && isCancelled()) return out;
        const auto &x = places[p];
        if (only != -1 && x.book != only) continue;
        const QStringView verse = QStringView(text).mid(x.start, (p + 1 < places.size() ? places[p + 1].start : text.size()) - x.start);
        bool all = true;
        for (const auto &t : matchers) { bool any = false; for (const auto &m : t) if (m.indexIn(verse) >= 0) { any = true; break; } if (!any) { all = false; break; } }
        if (all) take(p);
    }
    return out;
}
QList<BibleSearch::Word> BibleSearch::marks(const QString &text, const QString &query)
{
    QStringList asked;
    for (const auto &t : terms(query)) for (const auto &x : t) for (const auto &w : x.split(u' ', Qt::SkipEmptyParts)) asked.append(u' ' + w);
    QList<Word> out;
    for (const auto &w : text.split(u' ')) { const QString f = fold(w); out.append({w, std::any_of(asked.begin(), asked.end(), [&](const QString &t) { return f.contains(t); })}); }
    const auto typed = latinWords(query);
    if (typed.isEmpty() || lyrics::script(text) != lyrics::Script::Armenian) return out;
    QList<QStringList> folded;
    for (const auto &w : out) folded.append(fold(w.word).split(u' ', Qt::SkipEmptyParts));
    for (const auto &t : typed) for (const bool rare : {false, true}) {
        bool any = false;
        for (qsizetype i = 0; i < folded.size(); ++i) for (const auto &w : folded[i]) if (latin::fit(t, w, rare) >= latin::Fit::Begins) any = out[i].found = true;
        if (any) break;
    }
    return out;
}

} // namespace amvon
