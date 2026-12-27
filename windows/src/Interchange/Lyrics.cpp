#include "Lyrics.h"
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace amvon {

namespace {
QRegularExpression re(const QString &p) { return QRegularExpression(p, QRegularExpression::UseUnicodePropertiesOption); }
constexpr SectionKind allKinds[] = {SectionKind::Verse, SectionKind::PreChorus, SectionKind::Chorus, SectionKind::Bridge, SectionKind::Intro, SectionKind::Interlude, SectionKind::Tag, SectionKind::Ending};

/// Whole words. Matching ignores case and treats ё as е.
QStringList words(SectionKind k)
{
    switch (k) {
    case SectionKind::Verse: return {u"verse"_s, u"strophe"_s, u"stanza"_s, u"куплет"_s, u"строфа"_s, u"стих"_s, u"տուն"_s, u"քառյակ"_s, u"քառատող"_s};
    case SectionKind::PreChorus: return {u"pre-chorus"_s, u"prechorus"_s, u"pre chorus"_s, u"предприпев"_s, u"пред-припев"_s, u"пре-припев"_s, u"препев"_s, u"նախակրկներգ"_s};
    case SectionKind::Chorus: return {u"chorus"_s, u"refrain"_s, u"припев"_s, u"рефрен"_s, u"կրկներգ"_s};
    case SectionKind::Bridge: return {u"bridge"_s, u"бридж"_s, u"мост"_s, u"կամուրջ"_s, u"բրիջ"_s};
    case SectionKind::Intro: return {u"intro"_s, u"introduction"_s, u"вступление"_s, u"интро"_s, u"նախանվագ"_s, u"ներածություն"_s};
    case SectionKind::Interlude: return {u"interlude"_s, u"instrumental"_s, u"solo"_s, u"проигрыш"_s, u"интерлюдия"_s, u"соло"_s, u"инструментал"_s, u"միջնախաղ"_s, u"նվագ"_s};
    case SectionKind::Tag: return {u"tag"_s, u"vamp"_s, u"тег"_s, u"тэг"_s};
    case SectionKind::Ending: return {u"ending"_s, u"outro"_s, u"coda"_s, u"концовка"_s, u"окончание"_s, u"кода"_s, u"аутро"_s, u"վերջաբան"_s, u"վերջ"_s, u"ավարտ"_s};
    }
    return {};
}
/// Accepted only in brackets, with a number or with a colon, because they could be ordinary text.
QStringList shortForms(SectionKind k)
{
    switch (k) {
    case SectionKind::Verse: return {u"v"_s, u"к"_s, u"куп"_s, u"տ"_s};
    case SectionKind::PreChorus: return {u"pc"_s};
    case SectionKind::Chorus: return {u"c"_s, u"ch"_s, u"п"_s, u"пр"_s, u"прип"_s, u"կրկ"_s, u"կրկն"_s, u"կր"_s};
    case SectionKind::Bridge: return {u"b"_s, u"br"_s, u"бр"_s};
    case SectionKind::Intro: return {u"i"_s};
    case SectionKind::Interlude: return {u"инстр"_s};
    case SectionKind::Tag: return {u"t"_s};
    case SectionKind::Ending: return {u"e"_s, u"end"_s, u"конец"_s};
    }
    return {};
}
struct Pattern { SectionKind kind; QRegularExpression full, shorter; };
const QList<Pattern> &patterns()
{
    static const QList<Pattern> all = [] {
        QList<Pattern> out;
        for (const auto k : allKinds) {
            auto make = [](QStringList w, const QString &number) {
                std::stable_sort(w.begin(), w.end(), [](const QString &a, const QString &b) { return a.size() > b.size(); });
                for (auto &x : w) x = QRegularExpression::escape(x);
                return re(u"^(?:(\\d{1,2})\\s*[-‑.]?\\s*(?:st|nd|rd|th|й|ый|ой|я|ая|е|ое|րդ|ին)?\\s+)?(?:"_s + w.join(u'|') + u")\\.?\\s*(?:№|#|n)?\\s*"_s + number + u"$"_s);
            };
            const QString n = u"(\\d{1,2}|i{1,3}|iv|v|vi{0,3}|[abcабв])?(?:\\s*[-‑]?\\s*(?:й|я|րդ))?"_s;
            out.append({k, make(words(k), n), make(words(k) + shortForms(k), u"(\\d{1,2})?"_s)});
        }
        return out;
    }();
    return all;
}
std::optional<int> number(const QString &t)
{
    if (t.isEmpty()) return std::nullopt;
    bool ok = false;
    if (const int n = t.toInt(&ok); ok) return n;
    static const QHash<QString, int> roman{{u"i"_s, 1}, {u"ii"_s, 2}, {u"iii"_s, 3}, {u"iv"_s, 4}, {u"v"_s, 5}, {u"vi"_s, 6}, {u"vii"_s, 7}, {u"viii"_s, 8}, {u"a"_s, 1}, {u"b"_s, 2}, {u"c"_s, 3}, {u"а"_s, 1}, {u"б"_s, 2}, {u"в"_s, 3}};
    const auto i = roman.constFind(t);
    return i == roman.constEnd() ? std::nullopt : std::optional(*i);
}
std::optional<lyrics::Header> headerName(const QString &s, bool allowShort)
{
    for (const auto &p : patterns())
        if (const auto m = p.full.match(s); m.hasMatch()) { auto n = number(m.captured(1)); if (!n) n = number(m.captured(2)); return lyrics::Header{p.kind, n, {}}; }
    for (const auto &p : patterns()) {
        const auto m = p.shorter.match(s);
        if (!m.hasMatch()) continue;
        auto n = number(m.captured(1));
        if (!n) n = number(m.captured(2));
        if (allowShort || (n && s.size() <= 4 && s[0].unicode() < 128)) return lyrics::Header{p.kind, n, {}};
    }
    return std::nullopt;
}
QString trimmed(const QString &s, QStringView of)
{
    qsizetype a = 0, z = s.size();
    while (a < z && of.contains(s[a])) ++a;
    while (z > a && of.contains(s[z - 1])) --z;
    return s.mid(a, z - a);
}
QString lowered(QStringView s) { return s.toString().toLower().replace(u'ё', u'е'); }

using Block = QStringList;
struct Raw { std::optional<QString> name, base; int occurrence = 0; QList<Block> blocks, second; };

std::pair<std::optional<QString>, QList<Raw>> sections(const QString &text, const LyricOptions &o)
{
    QString clean = text;
    clean.replace(u"\r\n"_s, u"\n"_s).replace(u'\r', u'\n').replace(QChar(0x2028), u'\n').replace(QChar(0x2029), u"\n\n"_s).replace(QChar(0x0C), u"\n\n"_s).remove(QChar(0xFEFF)).replace(QChar(0xA0), u' ');
    QList<Raw> out{Raw()};
    Block block;
    QHash<QString, int> counts;
    bool sawHeader = false;
    auto flush = [&] { if (!block.isEmpty()) { out.last().blocks.append(block); block.clear(); } };
    for (const auto &line : clean.split(u'\n')) {
        const QString l = line.trimmed();
        if (l.isEmpty()) { flush(); continue; }
        const auto h = o.recognisesGroups ? lyrics::header(l, block.isEmpty()) : std::nullopt;
        if (!h) { block.append(l); continue; }
        flush();
        const QString base = name(h->kind), full = h->number ? base + u' ' + QString::number(*h->number) : base;
        Raw r; r.name = full; r.base = base; r.occurrence = counts[full]++;
        out.append(r);
        sawHeader = true;
        if (!h->rest.isEmpty()) block.append(h->rest);
    }
    flush();
    std::optional<QString> title;
    // A lone first line before the first group is the name of the song.
    if (sawHeader && out[0].blocks.size() == 1 && out[0].blocks[0].size() == 1) { title = out[0].blocks[0][0]; out.removeFirst(); }
    if (!out.isEmpty() && !out[0].name && out[0].blocks.isEmpty()) out.removeFirst();
    return {title, out};
}

// MARK: Two languages
using Row = QList<Block>; ///< the lines of one slide, for each box

/// The alphabet whose lines go into the first box.
lyrics::Script leadingScript(const QList<Raw> &s, bool armenianFirst)
{
    using lyrics::Script;
    QList<Script> scripts;
    for (const auto &r : s) for (const auto &b : r.blocks) for (const auto &l : b) if (const auto x = lyrics::script(l); x != Script::Other) scripts.append(x);
    if (scripts.contains(Script::Armenian)) {
        if (armenianFirst) return Script::Armenian;
        for (const auto x : scripts) if (x != Script::Armenian) return x;
        return Script::Latin;
    }
    return scripts.isEmpty() ? Script::Latin : scripts.first();
}
/// With Armenian in the text only it is told apart, so a Latin word inside a Russian song stays in place.
bool isFirst(lyrics::Script s, lyrics::Script first)
{
    using lyrics::Script;
    if (first == Script::Armenian) return s == Script::Armenian;
    return s != Script::Armenian && (s == first || first == Script::Other);
}
QList<Row> paired(const Raw &s, const LyricOptions &o, lyrics::Script first)
{
    QList<Row> out;
    switch (o.pairing) {
    case LyricOptions::Pairing::Separate:
        for (qsizetype i = 0; i < qMax(s.blocks.size(), s.second.size()); ++i) out.append({s.blocks.value(i), s.second.value(i)});
        break;
    case LyricOptions::Pairing::Blocks:
        for (qsizetype i = 0; i < s.blocks.size(); i += 2) out.append({s.blocks[i], s.blocks.value(i + 1)});
        break;
    case LyricOptions::Pairing::Lines:
        for (const auto &b : s.blocks) { Row r{{}, {}}; for (qsizetype i = 0; i < b.size(); ++i) r[i % 2].append(b[i]); out.append(r); }
        break;
    case LyricOptions::Pairing::Alphabet:
        for (const auto &b : s.blocks) {
            Row r{{}, {}};
            int last = 0;
            for (const auto &l : b) { // lines without letters stay with the line above
                const auto k = lyrics::script(l);
                const int box = k == lyrics::Script::Other ? last : isFirst(k, first) ? 0 : 1;
                r[box].append(l);
                last = box;
            }
            // A block in one language followed by a block in the other is one slide.
            if (!out.isEmpty()) {
                Row &p = out.last();
                if (p[0].isEmpty() != p[1].isEmpty() && r[0].isEmpty() != r[1].isEmpty() && p[0].isEmpty() != r[0].isEmpty()) { if (r[0].isEmpty()) p[1] = r[1]; else p[0] = r[0]; continue; }
            }
            out.append(r);
        }
        break;
    }
    return out;
}
/// Divides one slide into several with at most `n` lines, keeping the languages together.
QList<Row> chunk(const Row &boxes, int n)
{
    if (n <= 0) return {boxes};
    qsizetype count = 1;
    for (const auto &b : boxes) count = qMax(count, (b.size() + n - 1) / n);
    if (count <= 1) return {boxes};
    QList<Row> out;
    for (qsizetype i = 0; i < count; ++i) {
        Row r;
        for (const auto &b : boxes) {
            // A shorter translation is spread over the same number of slides.
            const qsizetype per = (b.size() + n - 1) / n == count ? n : qMax<qsizetype>(1, qsizetype(std::ceil(double(b.size()) / double(count))));
            r.append(b.mid(i * per, per));
        }
        out.append(r);
    }
    return out;
}
} // namespace

QString name(SectionKind k)
{
    switch (k) {
    case SectionKind::Verse: return u"Verse"_s;
    case SectionKind::PreChorus: return u"Pre-chorus"_s;
    case SectionKind::Chorus: return u"Chorus"_s;
    case SectionKind::Bridge: return u"Bridge"_s;
    case SectionKind::Intro: return u"Intro"_s;
    case SectionKind::Interlude: return u"Interlude"_s;
    case SectionKind::Tag: return u"Tag"_s;
    case SectionKind::Ending: return u"Ending"_s;
    }
    return {};
}
QString title(LyricOptions::Pairing p)
{
    switch (p) {
    case LyricOptions::Pairing::Alphabet: return u"Sort by alphabet"_s;
    case LyricOptions::Pairing::Lines: return u"Every other line"_s;
    case LyricOptions::Pairing::Blocks: return u"Every other block"_s;
    case LyricOptions::Pairing::Separate: return u"Two texts"_s;
    }
    return {};
}
QString help(LyricOptions::Pairing p)
{
    switch (p) {
    case LyricOptions::Pairing::Alphabet: return u"Each line goes to a box by its letters: Armenian, Cyrillic or Latin."_s;
    case LyricOptions::Pairing::Lines: return u"Lines alternate: first language, second language."_s;
    case LyricOptions::Pairing::Blocks: return u"Blocks separated by blank lines alternate between the languages."_s;
    case LyricOptions::Pairing::Separate: return u"Paste the second language into its own field, divided the same way."_s;
    }
    return {};
}

lyrics::Script lyrics::script(QStringView s)
{
    int a = 0, c = 0, l = 0;
    for (const QChar q : s) {
        const auto u = q.unicode();
        if ((u >= 0x531 && u <= 0x588) || (u >= 0xFB13 && u <= 0xFB17)) ++a;
        else if (u >= 0x400 && u <= 0x52F) ++c;
        else if ((u >= 0x41 && u <= 0x5A) || (u >= 0x61 && u <= 0x7A) || (u >= 0xC0 && u <= 0x24F)) ++l;
    }
    const int m = std::max({a, c, l});
    return m == 0 ? Script::Other : m == a ? Script::Armenian : m == c ? Script::Cyrillic : Script::Latin;
}

std::optional<lyrics::Header> lyrics::header(const QString &line, bool startsBlock)
{
    if (line.size() > 200) return std::nullopt;
    QString s = lowered(line);
    // Repeat marks say nothing about the group.
    static const QRegularExpression repeats = re(u"[\\[(]?\\s*(?:[xх×]\\s*\\d{1,2}|\\d{1,2}\\s*[xх×]|\\d{1,2}\\s*(?:раза?|անգամ))\\s*[\\])]?\\s*:?\\s*$"_s), brackets = re(u"^[\\[({<*].*[\\])}>*]\\s*[:.]?$"_s), hymn = re(u"^(\\d{1,2})\\s*[.)]\\s*"_s);
    s = s.remove(repeats).trimmed();
    const bool bracketed = brackets.match(s).hasMatch(), colon = s.endsWith(u':') || s.endsWith(u'՝') || s.endsWith(u'։');
    s = trimmed(s, u"[](){}<>*:.-–—՝։ #\t");
    if (!s.isEmpty()) if (const auto h = headerName(s, bracketed || colon)) return h;
    // “Chorus: first line of the text”
    qsizetype i = 0;
    while (i < line.size() && line[i] != u':' && line[i] != u'՝') ++i;
    if (i < line.size() && i <= 24) {
        const QString rest = line.mid(i + 1).trimmed(), before = trimmed(lowered(QStringView(line).left(i)), u"[](){}<>*. ");
        if (!rest.isEmpty()) if (auto h = headerName(before, true)) { h->rest = rest; return h; }
    }
    // “1. First line of the verse”, as printed in hymn books
    if (startsBlock) if (const auto m = hymn.match(line); m.hasMatch()) if (const int n = m.captured(1).toInt(); n >= 1 && n <= 30) return Header{SectionKind::Verse, n, line.mid(m.capturedEnd()).trimmed()};
    return std::nullopt;
}

LyricDeck lyrics::parse(const QString &text, const QString &second, const LyricOptions &o)
{
    const bool two = o.twoLanguages;
    auto [title, raw] = sections(text, o);
    if (two && o.pairing == LyricOptions::Pairing::Separate) {
        const auto other = sections(second, o).second;
        for (qsizetype i = 0; i < raw.size(); ++i) {
            const Raw *twin = i < other.size() ? &other[i] : nullptr;
            for (const auto &x : other) if (x.name && x.name == raw[i].name && x.occurrence == raw[i].occurrence) { twin = &x; break; }
            if (twin) raw[i].second = twin->blocks;
        }
    }
    LyricDeck deck;
    deck.title = title;
    deck.boxes = two ? QStringList{o.firstBox, o.secondBox} : QStringList{o.firstBox};
    const QString armenian = u"Armenian"_s;
    const bool armenianFirst = o.secondBox.compare(armenian, Qt::CaseInsensitive) != 0 && o.firstBox.compare(armenian, Qt::CaseInsensitive) == 0;
    const Script first = two && o.pairing == LyricOptions::Pairing::Alphabet ? leadingScript(raw, armenianFirst) : Script::Other;
    QList<int> order;
    QSet<QString> used;
    bool isRepeated = false;
    static const QRegularExpression digits(u" \\d+$"_s);
    for (const auto &s : raw) {
        QList<QStringList> texts;
        QList<Row> slides;
        if (two) slides = paired(s, o, first); else for (const auto &b : s.blocks) slides.append(Row{b});
        for (const auto &r : slides) for (const auto &c : chunk(r, o.linesPerSlide)) {
            QStringList t;
            for (const auto &b : c) t.append(b.join(u'\n'));
            if (!std::all_of(t.begin(), t.end(), [](const QString &x) { return x.isEmpty(); })) texts.append(t);
        }
        if (s.name) {
            qsizetype i = 0;
            for (; i < deck.sections.size(); ++i) { const auto &d = deck.sections[i]; if (d.name == *s.name || (s.base && d.name.startsWith(*s.base + u' ') && d.slides == texts)) break; }
            if (i < deck.sections.size() && (texts.isEmpty() || deck.sections[i].slides == texts)) { // the group is only named, or written out again
                order.append(int(i));
                isRepeated = true;
                continue;
            }
        }
        if (texts.isEmpty()) continue;
        QString name = s.name.value_or(used.isEmpty() ? u"Verse 1"_s : u"Verse"_s);
        if (used.contains(name) || name == u"Verse") {
            const QString base = QString(name).remove(digits);
            int n = base == u"Verse" ? 1 : 2;
            do { name = base + u' ' + QString::number(n); ++n; } while (used.contains(name));
        }
        used.insert(name);
        order.append(int(deck.sections.size()));
        deck.sections.append({name, texts});
    }
    if (isRepeated) deck.order = order;
    return deck;
}

} // namespace amvon
