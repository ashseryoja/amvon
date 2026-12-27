#include "ArmenianLatin.h"
#include "BibleSearch.h"
#include <QStringList>

using namespace Qt::StringLiterals;

namespace amvon {

namespace {
constexpr int letterCount = 0x588 - 0x561 + 1;
struct Ways { const char16_t *letters; const char *usual, *rare; };
/// The usual ways first, then those that are only tried when nothing else fits: other habits, Western Armenian, letters left out.
constexpr Ways ways[] = {
    {u"ա", "a", ""}, {u"բ", "b", "p"}, {u"գ", "g", "k q"}, {u"դ", "d", "t"}, {u"ե", "e ye", "i ie je"}, {u"զ", "z", "s"}, {u"ը", "y e @", "i u a -"}, {u"թ", "t th", "d"}, {u"ժ", "zh j", "z g"}, {u"ի", "i ee y", "e"},
    {u"լ", "l", ""}, {u"խ", "x kh", "h k q"}, {u"ծ", "ts c tz", "dz s z"}, {u"կ", "k", "g c q"}, {u"հ", "h", "y j -"}, {u"ձ", "dz", "z ts tz j"}, {u"ղ", "gh x", "g l kh h r q"}, {u"ճ", "ch tch", "j c dj"}, {u"մ", "m", ""},
    {u"յ", "y i j", "h -"}, {u"ն", "n", ""}, {u"շ", "sh", "s"}, {u"ո", "o vo", "u a"}, {u"չ", "ch", "c sh tch"}, {u"պ", "p", "b"}, {u"ջ", "j dj dzh", "ch g"}, {u"ռ", "r rr", ""}, {u"ս", "s", "z c"}, {u"վ", "v w", "f u"},
    {u"տ", "t", "d th"}, {u"ր", "r", ""}, {u"ց", "c ts", "s ch tc tz"}, {u"փ", "p ph f", "b"}, {u"ք", "q k", "c kh g h"}, {u"օ", "o", ""}, {u"ֆ", "f", ""}, {u"և", "ev yev ew yew eu", "ef yef"},
    {u"ու", "u ou oo", "o v w"}, {u"ույ", "oy", ""}, {u"յա", "ea ia a", ""}, {u"յո", "eo io", ""}, {u"յե", "e", ""}, {u"յի", "i", ""}
};
struct Way { QList<quint16> rest; QByteArray typed; };
using Table = QList<QList<Way>>;
/// For the first letter of a group: every way to write it, longer groups as well.
Table table(bool rare)
{
    Table t(letterCount);
    for (const auto &w : ways) {
        const auto l = latin::letters(QStringView(w.letters));
        for (const auto &s : (QByteArray(w.usual) + (rare ? ' ' + QByteArray(w.rare) : QByteArray())).split(' ')) if (!s.isEmpty()) t[l[0]].append({l.mid(1), s == "-" ? QByteArray() : s});
    }
    return t;
}
const Table &usualWays() { static const Table t = table(false); return t; }
const Table &allWays() { static const Table t = table(true); return t; }
bool isVowel(quint16 l) { static const QList<quint16> v = latin::letters(u"աեէըիոօև"); return v.contains(l); }

struct Walk {
    const QByteArray &t;
    std::span<const quint16> word;
    const Table &table;
    bool rare;
    quint16 plainT, plainTh;

    bool isConsonant(qsizetype i) const { return i >= 0 && size_t(i) < word.size() && word[size_t(i)] < letterCount && !isVowel(word[size_t(i)]); }
    latin::Fit at(qsizetype i, qsizetype j) const
    {
        using latin::Fit;
        const auto n = qsizetype(word.size());
        if (j == n) return i == t.size() ? Fit::Whole : Fit::None;
        if (i == t.size()) return Fit::Begins;
        Fit best = Fit::None;
        const quint16 letter = word[size_t(j)];
        if (letter >= letterCount) { if (letter - letterCount == uchar(t[i])) best = at(i + 1, j + 1); }
        else {
            for (const auto &way : table[letter]) {
                if (j + way.rest.size() >= n) { if (!way.rest.isEmpty()) continue; }
                bool same = true;
                for (qsizetype k = 0; k < way.rest.size() && same; ++k) same = word[size_t(j + 1 + k)] == way.rest[k];
                if (!same) continue;
                qsizetype m = 0;
                while (m < way.typed.size() && i + m < t.size() && way.typed[m] == t[i + m]) ++m;
                if (m == way.typed.size()) best = qMax(best, at(i + m, j + 1 + way.rest.size()));
                else if (i + m == t.size() && m > 0) best = qMax(best, Fit::Opens);
                if (best == Fit::Whole) return best;
            }
            // One letter for a double one.
            if (j > 0 && isConsonant(j) && (letter == word[size_t(j - 1)] || (word[size_t(j - 1)] == plainT && letter == plainTh))) best = qMax(best, at(i, j + 1));
        }
        if (!rare || best >= Fit::Begins) return best;
        // The short sound nobody writes in Armenian, “tsnendots”, and a letter typed twice.
        if (QByteArrayView("yeiua@").contains(t[i]) && isConsonant(j) && (j == 0 ? isConsonant(1) : isConsonant(j - 1))) best = qMax(best, at(i + 1, j));
        if (i > 0 && t[i] == t[i - 1] && (i < 2 || t[i] != t[i - 2])) best = qMax(best, at(i + 1, j));
        return best;
    }
};
}

QList<quint16> latin::letters(QStringView s)
{
    QList<quint16> out;
    out.reserve(s.size());
    for (const QChar c : s) { const auto v = c.unicode(); out.append(v >= 0x561 && v <= 0x588 ? quint16(v - 0x561) : quint16(letterCount + qMin<int>(v, 0xF000))); }
    return out;
}
std::optional<QByteArray> latin::typed(QStringView s)
{
    QByteArray out;
    bool hasLetters = false;
    for (const QChar c : s.toString().toLower().normalized(QString::NormalizationForm_C)) {
        switch (c.unicode()) {
        case u'š': out += "sh"; hasLetters = true; continue;
        case u'č': out += "ch"; hasLetters = true; continue;
        case u'ž': out += "zh"; hasLetters = true; continue;
        case u'ǰ': out += 'j'; hasLetters = true; continue;
        case u'ł': case u'ġ': out += "gh"; hasLetters = true; continue;
        case u'ə': case u'ë': case u'ĕ': case u'@': out += '@'; hasLetters = true; continue;
        default: break;
        }
        const char16_t b = BibleSearch::base(c);
        if (b >= u'a' && b <= u'z') { out += char(b); hasLetters = true; } else if (b >= u'0' && b <= u'9') out += char(b); else if (b > 1) return std::nullopt;
    }
    return hasLetters ? std::optional(out) : std::nullopt;
}
latin::Fit latin::fit(const QByteArray &t, std::span<const quint16> word, bool rare)
{
    if (t.isEmpty() || word.empty()) return Fit::None;
    static const quint16 plainT = letters(u"տ")[0], plainTh = letters(u"թ")[0];
    return Walk{t, word, rare ? allWays() : usualWays(), rare, plainT, plainTh}.at(0, 0);
}

} // namespace amvon
