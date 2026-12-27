#include "BibleFiles.h"
#include "BibleBooks.h"
#include "Core/Workspace.h"
#include "Interchange/Lyrics.h"
#include "Interchange/Xml.h"
#include "Interchange/Zip.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringDecoder>
#include <QSet>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace amvon {

using K = Failure::Kind;

// MARK: Collecting
static bool hasVerses(const Bible::Book &b) { return std::any_of(b.chapters.begin(), b.chapters.end(), [](const auto &c) { return !c.isEmpty(); }); }
qsizetype BibleCollector::place(const QString &code)
{
    const auto i = index.constFind(code);
    if (i != index.constEnd()) return *i;
    books.append({code, {}, {}});
    index.insert(code, books.size() - 1);
    return books.size() - 1;
}
void BibleCollector::name(const QString &code, const QString &name) { auto &b = books[place(code)]; if (b.name.isEmpty()) b.name = clean(name); }
void BibleCollector::add(const QString &code, int chapter, int verse, std::optional<int> end, const QString &text)
{
    const QString t = clean(text);
    if (t.isEmpty() || chapter < 1 || chapter > 200 || verse < 0 || verse > 300) return;
    auto &b = books[place(code)];
    while (b.chapters.size() < chapter) b.chapters.append(Bible::Chapter());
    auto &c = b.chapters[chapter - 1];
    qsizetype at = c.size();
    while (at > 0 && c[at - 1].number > verse) --at;
    if (at > 0 && c[at - 1].number == verse) { c[at - 1].text += u' ' + t; return; }
    c.insert(at, Bible::Verse(verse, t, end && *end > verse && *end <= 300 ? end : std::nullopt));
}
QString BibleCollector::clean(const QString &s)
{
    QString t = s;
    t.remove(QChar(0xAD)).replace(u'¶', u' ');
    t = t.simplified();
    // A space before a comma or point is left behind where a note was.
    QString out;
    out.reserve(t.size());
    for (qsizetype i = 0; i < t.size(); ++i) {
        if (t[i] == u' ' && i + 1 < t.size() && (t[i + 1] == u',' || t[i + 1] == u'.') && (i + 2 == t.size() || t[i + 2] == u' ')) continue;
        out += t[i];
    }
    return out;
}

namespace {
/// The number a text begins with.
std::optional<int> leading(QStringView s)
{
    qsizetype n = 0;
    while (n < s.size() && s[n].isDigit()) ++n;
    bool ok = false;
    const int v = s.left(n).toInt(&ok);
    return ok ? std::optional(v) : std::nullopt;
}
/// “2-3”, “2–3” or “2,3”
std::pair<std::optional<int>, std::optional<int>> span(const QString &s)
{
    static const QRegularExpression dashes(u"[–—,\\-]"_s);
    const auto p = s.split(dashes);
    return {leading(p[0].trimmed()), p.size() > 1 ? leading(p.last().trimmed()) : std::nullopt};
}

// MARK: USFM
struct Usfm {
    std::optional<QString> title;
    QList<Bible::Book> books;
};
class UsfmReader {
    const QString s;
    qsizetype i = 0;
    BibleCollector out;
    QString code, buffer;
    int chapter = 0;
    std::optional<std::pair<int, std::optional<int>>> verse;

    void flush() { if (!code.isEmpty() && verse && chapter > 0) out.add(code, chapter, verse->first, verse->second, buffer); buffer.clear(); }
    QString line() { const qsizetype a = i; while (i < s.size() && s[i] != u'\n') ++i; return s.mid(a, i - a).trimmed(); }
    QString word() { while (i < s.size() && s[i] == u' ') ++i; const qsizetype a = i; while (i < s.size() && s[i] != u' ' && s[i] != u'\n' && s[i] != u'\\') ++i; return s.mid(a, i - a); }
    /// “\id GEN - Name of the translation”; file names and dates are not names.
    static std::optional<QString> name(const QString &rest)
    {
        QString t = rest.split(u" - "_s).last();
        auto isEdge = [](QChar c) { return c == u' ' || c == u'-' || c == u'–'; };
        while (!t.isEmpty() && isEdge(t[0])) t.remove(0, 1);
        while (!t.isEmpty() && isEdge(t.back())) t.chop(1);
        static const QRegularExpression no(u"\\d|\\.u?sfm"_s, QRegularExpression::CaseInsensitiveOption);
        return t.size() > 3 && t.size() < 80 && !no.match(t).hasMatch() ? std::optional(t) : std::nullopt;
    }
public:
    explicit UsfmReader(QString t) : s(t.replace(u"\r\n"_s, u"\n"_s).replace(u'\r', u'\n').replace(u'~', u' ').replace(u"//"_s, u" "_s)) {}
    Usfm read()
    {
        /// Markers whose text up to the end of the line is not part of a verse.
        static const QSet<QString> headings = [] { const auto l = u"ide sts rem usfm toc toca mt mte ms mr s sr r d sp cl cp cd imt is ip ipi im imi ipq imq ipr iq ib ili iot io iex imte ie h id restore qa sd lit periph k"_s.split(u' '); return QSet<QString>(l.begin(), l.end()); }();
        /// Markers with an end marker whose content is left out.
        static const QSet<QString> notes = [] { const auto l = u"f fe ef x ex fig rq va vp ca pro xt jmp"_s.split(u' '); return QSet<QString>(l.begin(), l.end()); }();
        static const QSet<QString> paragraphs = [] { const auto l = u"p m q pi li nb b pc qc qr qm qd mi pm pmo pmc pmr po pr cls tr tc tcr th thr lh lf lim ph"_s.split(u' '); return QSet<QString>(l.begin(), l.end()); }();
        Usfm r;
        QHash<QString, QString> names;
        auto known = [&](const QString &c, const char16_t *m) { return names.value(c + u' ' + QString::fromUtf16(m)); };
        while (i < s.size()) {
            if (s[i] != u'\\') { buffer += s[i] == u'\n' ? QChar(u' ') : s[i]; ++i; continue; }
            ++i;
            if (i < s.size() && s[i] == u'+') ++i;
            const qsizetype a = i;
            while (i < s.size() && (s[i].isLetterOrNumber() || s[i] == u'-')) ++i;
            const QString m = s.mid(a, i - a);
            if (i < s.size() && s[i] == u'*') { ++i; continue; }
            QString base = m;
            while (!base.isEmpty() && base.back().isDigit()) base.chop(1);
            if (m.endsWith(u"-s") || m.endsWith(u"-e") || m.startsWith(u'z')) { // milestones: \zaln-s |attributes\*
                while (i < s.size() && s[i] != u'\\' && s[i] != u'\n') ++i;
                if (i + 1 < s.size() && s[i] == u'\\' && s[i + 1] == u'*') i += 2;
                continue;
            }
            if (m == u"id") {
                flush();
                verse.reset();
                chapter = 0;
                const QString w = word().toUpper();
                const auto *b = BibleBook::byCode(w);
                code = b ? b->code : w;
                const auto n = name(line());
                if (!r.title) r.title = n;
            } else if (m == u"c") { flush(); verse.reset(); chapter = leading(word()).value_or(0); }
            else if (m == u"v") { flush(); const auto [from, to] = span(word()); verse.reset(); if (from) verse = {*from, to}; }
            else if (m == u"h" || m == u"toc1" || m == u"toc2" || m == u"mt" || m == u"mt1") {
                const QString l = line();
                if (code.isEmpty()) continue;
                if (!l.isEmpty()) names.insert(code + u' ' + m, l);
                if (m == u"toc2" || m == u"h") { QString n = known(code, u"h"); if (n.isEmpty()) n = known(code, u"toc2"); if (!n.isEmpty()) out.name(code, n); }
            } else if (notes.contains(base)) {
                // Up to the matching end marker, or to the end of the paragraph if there is none.
                const QString end = u'\\' + m + u'*';
                qsizetype j = i;
                bool found = false;
                while (j < s.size() && j - i < 20000) {
                    if (s[j] == u'\\') {
                        if (QStringView(s).mid(j).startsWith(end)) { found = true; break; }
                        if (j + 2 < s.size() && (s[j + 1] == u'v' || s[j + 1] == u'c') && s[j + 2] == u' ') break;
                    }
                    ++j;
                }
                if (found) i = j + end.size(); else line();
            } else if (headings.contains(base)) line();
            else if (base == u"w" || base == u"rb") { // \w word|attributes\w*
                while (i < s.size() && s[i] != u'\\' && s[i] != u'|') { buffer += s[i] == u'\n' ? QChar(u' ') : s[i]; ++i; }
                if (i < s.size() && s[i] == u'|') while (i < s.size() && s[i] != u'\\') ++i;
            } else {
                if (paragraphs.contains(base)) buffer += u' ';
                if (i < s.size() && s[i] == u' ') ++i; // the space after a marker belongs to the marker
            }
        }
        flush();
        for (const auto &b : QList(out.books)) if (b.name.isEmpty()) for (const auto *m : {u"h", u"toc2", u"toc1", u"mt1", u"mt"}) if (const QString n = known(b.code, m); !n.isEmpty()) { out.name(b.code, n); break; }
        r.books = out.books;
        return r;
    }
};

// MARK: XML
/// Shared by the XML formats: gathers text of the current verse and leaves out notes and headings.
class BibleXml : public XmlReader {
protected:
    using Attributes = QHash<QString, QString>;
    BibleCollector out;
    QHash<QString, QString> info;
    QString text;
    int skip = 0;
    QSet<QString> ignored;
    void start(const QString &e, const Attributes &a) override
    {
        const QString k = e.toLower();
        if (skip > 0 || ignored.contains(k)) { ++skip; return; }
        Attributes low;
        for (auto i = a.begin(); i != a.end(); ++i) low.insert(i.key().toLower(), i.value());
        begin(k, low);
    }
    void end(const QString &e) override { if (skip > 0) { --skip; return; } finish(e.toLower()); }
    void characters(const QString &s) override { if (skip == 0) text += s; }
    virtual void begin(const QString &k, const Attributes &a) = 0;
    virtual void finish(const QString &k) = 0;
    static std::optional<int> number(const QString &s) { return leading(QStringView(s).trimmed()); }
    static QString either(const Attributes &a, std::initializer_list<QString> names) { for (const auto &n : names) if (const auto i = a.constFind(n); i != a.constEnd()) return *i; return {}; }
};
class OsisReader : public BibleXml {
    struct Verse { QString code; int chapter, verse; std::optional<int> end; };
    std::optional<Verse> verse;
    bool inHeader = false, container = false;
    QString header;
    void flush() { if (verse) out.add(verse->code, verse->chapter, verse->verse, verse->end, text); verse.reset(); text.clear(); }
    /// “Gen.1.1 Gen.1.2” or “Bible.KJV:Gen.1.1!a”
    static std::optional<Verse> address(const QString &s)
    {
        QList<QStringList> ids;
        for (const auto &x : s.split(u' ', Qt::SkipEmptyParts)) if (const auto p = x.split(u':').last().split(u'!')[0].split(u'.'); p.size() >= 3) ids.append(p);
        if (ids.isEmpty()) return std::nullopt;
        const auto &a = ids[0];
        const auto c = number(a[1]), v = number(a[2]);
        if (!c || !v) return std::nullopt;
        const auto *b = BibleBook::byOsis(a[0]);
        QString code = b ? b->code : BibleBook::find(a[0]).code;
        if (code.isEmpty()) code = a[0].toUpper();
        return Verse{code, *c, *v, ids.size() > 1 ? number(ids.last()[2]) : std::nullopt};
    }
    void start(const QString &e, const Attributes &a) override
    {
        if (e == u"header") inHeader = true;
        if (inHeader) { header.clear(); if (e == u"work" && !info.contains(u"id"_s) && a.contains(u"osisWork"_s)) info.insert(u"id"_s, a.value(u"osisWork"_s)); return; }
        if (e == u"osisText" && a.contains(u"lang"_s)) info.insert(u"language"_s, a.value(u"lang"_s));
        BibleXml::start(e, a);
    }
    void characters(const QString &s) override { if (inHeader) header += s; else BibleXml::characters(s); }
    void end(const QString &e) override
    {
        if (!inHeader) { BibleXml::end(e); return; }
        if (e == u"header") inHeader = false;
        else if (e == u"title") { if (!info.contains(u"title"_s)) info.insert(u"title"_s, header); }
        else if (e == u"language") { if (!info.contains(u"language"_s)) info.insert(u"language"_s, header.trimmed()); }
    }
    void begin(const QString &k, const Attributes &a) override
    {
        static const QSet<QString> spaces{u"p"_s, u"l"_s, u"lg"_s, u"lb"_s, u"q"_s, u"item"_s, u"row"_s, u"cell"_s};
        if (k == u"verse") {
            flush();
            if (a.contains(u"eid"_s)) return;
            verse = address(either(a, {u"osisid"_s, u"sid"_s}));
            container = !a.contains(u"sid"_s);
        } else if (k == u"chapter" || k == u"div") { if (!a.contains(u"eid"_s)) flush(); }
        else if (verse && spaces.contains(k)) text += u' ';
    }
    void finish(const QString &k) override
    {
        // An empty element ends at once; its verse goes on until the next marker.
        if (k == u"verse") { if (container && !text.trimmed().isEmpty()) flush(); }
        else if (verse && (k == u"p" || k == u"l" || k == u"lg")) text += u' ';
    }
public:
    Bible read(const QByteArray &d)
    {
        ignored = {u"note"_s, u"title"_s, u"rdg"_s, u"revisiondesc"_s, u"figure"_s, u"catchword"_s};
        run(d);
        flush();
        return {BibleCollector::clean(info.value(u"title"_s)), info.value(u"id"_s), info.value(u"language"_s), out.books};
    }
};
class ZefaniaReader : public BibleXml {
    QString code;
    int chapter = 0;
    std::optional<std::pair<int, std::optional<int>>> verse;
    bool inInfo = false;
    void begin(const QString &k, const Attributes &a) override
    {
        static const QHash<int, QString> extra{{67, u"JDT"_s}, {68, u"WIS"_s}, {69, u"TOB"_s}, {70, u"SIR"_s}, {71, u"BAR"_s}, {72, u"1MA"_s}, {73, u"2MA"_s}, {76, u"MAN"_s}, {77, u"3MA"_s}, {78, u"4MA"_s}, {79, u"LJE"_s}, {80, u"1ES"_s}, {81, u"2ES"_s}};
        if (k == u"xmlbible") info.insert(u"biblename"_s, a.value(u"biblename"_s));
        else if (k == u"information") inInfo = true;
        else if (k == u"biblebook") {
            // The name decides, because Russian files may number the epistles in their own order.
            const QString name = a.value(u"bname"_s);
            const int n = number(a.value(u"bnumber"_s)).value_or(0);
            code = name.isEmpty() ? QString() : BibleBook::find(name).code;
            if (code.isEmpty()) if (const auto *b = BibleBook::number(n)) code = b->code;
            if (code.isEmpty()) code = extra.value(n);
            if (code.isEmpty()) code = BibleBook::find(a.value(u"bsname"_s)).code;
            if (code.isEmpty()) code = u'X' + QString::number(n);
            if (!name.isEmpty()) out.name(code, name);
        } else if (k == u"chapter") chapter = number(a.value(u"cnumber"_s)).value_or(0);
        else if (k == u"vers" || k == u"verse") { const auto [from, to] = span(a.value(u"vnumber"_s)); verse.reset(); if (from) verse = {*from, to}; text.clear(); }
        else if (k == u"br") text += u' ';
        else if (inInfo) text.clear();
    }
    void finish(const QString &k) override
    {
        if (k == u"information") inInfo = false;
        else if (k == u"vers" || k == u"verse") { if (!code.isEmpty() && verse) out.add(code, chapter, verse->first, verse->second, text); verse.reset(); text.clear(); }
        else if (inInfo && !info.contains(k) && !text.trimmed().isEmpty()) info.insert(k, text);
    }
public:
    Bible read(const QByteArray &d)
    {
        ignored = {u"note"_s, u"caption"_s, u"prolog"_s, u"remark"_s, u"xref"_s, u"media"_s};
        run(d);
        return {BibleCollector::clean(info.value(u"title"_s, info.value(u"biblename"_s))), BibleCollector::clean(info.value(u"identifier"_s)), BibleCollector::clean(info.value(u"language"_s)), out.books};
    }
};
/// `<bible><book number|name><chapter number><verse number>`, as published by several collections of public domain texts.
class SimpleReader : public BibleXml {
    QString code;
    int chapter = 0;
    std::optional<int> verse;
    static std::optional<int> count(const Attributes &a) { return number(either(a, {u"number"_s, u"n"_s, u"num"_s, u"id"_s})); }
    void begin(const QString &k, const Attributes &a) override
    {
        if (k == u"bible") { info.insert(u"name"_s, either(a, {u"translation"_s, u"name"_s, u"title"_s})); info.insert(u"language"_s, either(a, {u"lang"_s, u"language"_s})); }
        else if (k == u"book" || k == u"b") {
            QString name = a.value(u"name"_s);
            bool isNumber = false;
            a.value(u"n"_s).toInt(&isNumber);
            if (!a.contains(u"name"_s) && !isNumber) name = a.value(u"n"_s);
            code = name.isEmpty() ? QString() : BibleBook::find(name).code;
            if (code.isEmpty()) if (const auto *b = BibleBook::number(count(a).value_or(0))) code = b->code;
            if (code.isEmpty()) code = name.toUpper();
            if (!code.isEmpty() && !name.isEmpty()) out.name(code, name);
        } else if (k == u"chapter" || k == u"c") chapter = count(a).value_or(0);
        else if (k == u"verse" || k == u"v") { verse = count(a); text.clear(); }
    }
    void finish(const QString &k) override { if (k != u"verse" && k != u"v") return; if (!code.isEmpty() && verse) out.add(code, chapter, *verse, {}, text); verse.reset(); text.clear(); }
public:
    Bible read(const QByteArray &d)
    {
        ignored = {u"note"_s, u"title"_s, u"heading"_s};
        run(d);
        return {info.value(u"name"_s), {}, info.value(u"language"_s), out.books};
    }
};

// MARK: SoftProjector
Bible softProjector(const QString &text)
{
    Bible b;
    BibleCollector c;
    QHash<QString, QString> codes;
    for (auto l : QStringView(text).split(u'\n')) {
        if (l.endsWith(u'\r')) l.chop(1);
        const auto p = l.toString().split(u'\t');
        if (l.startsWith(u"##")) {
            if (p.size() < 2) continue;
            if (p[0] == u"##Title:") b.name = p[1].trimmed(); else if (p[0] == u"##Abbreviation:") b.abbreviation = p[1].trimmed();
            continue;
        }
        bool ok = false;
        if (p.size() == 3) {
            const int n = p[0].toInt(&ok);
            if (!ok) continue;
            QString code = BibleBook::find(p[1]).code;
            if (code.isEmpty()) { const auto *k = BibleBook::number(n); code = k ? k->code : u'X' + QString::number(n); }
            codes.insert(p[0], code);
            c.name(code, p[1]);
        } else if (p.size() >= 5 && codes.contains(p[1])) {
            const int chapter = p[2].toInt(&ok);
            if (!ok) continue;
            const int verse = p[3].toInt(&ok);
            if (ok) c.add(codes.value(p[1]), chapter, verse, {}, p.mid(4).join(u'\t'));
        }
    }
    b.books = c.books;
    return b;
}
void merge(Bible &a, const Bible &b)
{
    if (!b.name.isEmpty()) a.name = b.name;
    if (!b.abbreviation.isEmpty()) a.abbreviation = b.abbreviation;
    if (!b.language.isEmpty()) a.language = b.language;
    a.books += b.books;
}
QByteArray whole(const QString &path) { QFile f(path); if (!f.open(QIODevice::ReadOnly)) throw Failure(K::Missing, QFileInfo(path).fileName()); return f.readAll(); }
}

// MARK: Reading
const QStringList &biblefile::extensions() { static const QStringList l{u"usfm"_s, u"sfm"_s, u"xml"_s, u"osis"_s, u"spb"_s, u"db3"_s, u"zip"_s, u"txt"_s}; return l; }
std::optional<biblefile::Kind> biblefile::kind(const QByteArray &d)
{
    const QByteArray start = d.first(qMin<qsizetype>(d.size(), 64 << 10));
    // The cut may fall into the middle of a letter.
    QString head;
    for (int cut = 0; cut < 4 && head.isEmpty(); ++cut) { QStringDecoder u(QStringConverter::Utf8); const QString s = u(start.chopped(qMin<qsizetype>(cut, start.size()))); if (!u.hasError() && !s.contains(QChar(0))) head = s; }
    if (head.isEmpty()) head = decodeText(start).value_or(QString::fromLatin1(start));
    const auto i = QRegularExpression::CaseInsensitiveOption;
    static const QRegularExpression osis(u"<(\\w+:)?osis[\\s>]"_s), zefania(u"<XMLBIBLE[\\s>]"_s, i), simple(u"<bible[\\s>]"_s, i), usfm(u"(^|\\n)\\s*\\\\(id|c|v|h|mt\\d?) "_s);
    if (head.contains(u"##spDataVersion")) return Kind::SoftProjector;
    if (osis.match(head).hasMatch()) return Kind::Osis;
    if (zefania.match(head).hasMatch()) return Kind::Zefania;
    if (simple.match(head).hasMatch()) return Kind::Simple;
    if (usfm.match(head.replace(u'\r', u'\n')).hasMatch()) return Kind::Usfm;
    return std::nullopt;
}
Bible biblefile::finished(const Bible &b)
{
    Bible out = b;
    out.books.clear();
    for (const auto &x : b.books) {
        if (!hasVerses(x)) continue;
        const auto i = std::find_if(out.books.begin(), out.books.end(), [&](const auto &o) { return o.code == x.code; });
        if (i == out.books.end()) { out.books.append(x); continue; }
        for (qsizetype c = 0; c < x.chapters.size(); ++c) if (!x.chapters[c].isEmpty()) {
            while (i->chapters.size() <= c) i->chapters.append(Bible::Chapter());
            if (i->chapters[c].isEmpty()) i->chapters[c] = x.chapters[c];
        }
    }
    if (out.language.isEmpty() && !out.books.isEmpty())
        for (const auto &c : out.books[0].chapters) if (!c.isEmpty()) { const auto s = lyrics::script(c[0].text); if (s == lyrics::Script::Armenian) out.language = u"hy"_s; else if (s == lyrics::Script::Cyrillic) out.language = u"ru"_s; break; }
    for (auto &x : out.books) if (x.name.isEmpty()) { const auto *k = BibleBook::byCode(x.code); x.name = k ? k->name(out.language) : x.code; }
    return out;
}
Bible biblefile::read(const QString &path, const StopSign &sign)
{
    const QFileInfo info(path);
    const QString name = info.fileName();
    if (!info.exists()) throw Failure(K::Missing, name);
    struct Part { QString name; QByteArray data; };
    QList<Part> parts;
    const QString module = QLatin1String(biblemodule::fileExtension);
    if (info.isDir()) {
        if (const QString m = biblemodule::inside(path); !m.isEmpty()) return finished(biblemodule::read(m));
        auto list = QDir(path).entryInfoList(QDir::Files);
        std::sort(list.begin(), list.end(), [](const QFileInfo &a, const QFileInfo &b) { return files::before(a.fileName(), b.fileName()); });
        qint64 total = 0;
        for (const auto &f : list) {
            if (const QString e = f.suffix().toLower(); !extensions().contains(e) || e == u"zip") continue;
            if ((total += f.size()) > limit) throw Failure(K::BibleTooLarge, name);
            sign.check();
            parts.append({f.fileName(), whole(f.filePath())});
        }
    } else {
        if (info.size() > limit) throw Failure(K::BibleTooLarge, name);
        if (info.suffix().toLower() == module) return finished(biblemodule::read(path));
        const QByteArray d = whole(path);
        if (d.startsWith("PK")) {
            ZipReader::Limits l;
            l.total = l.memoryEntry = limit;
            l.entries = 5000;
            const ZipReader zip(d, l);
            QList<ZipEntry> all;
            for (const auto &e : zip.entries()) if (!e.isDirectory() && !e.isLink && !e.name.startsWith(u"__MACOSX")) all.append(e);
            auto isModule = [&](const ZipEntry &e) { return QFileInfo(e.name).suffix().toLower() == module; };
            const auto modules = std::count_if(all.begin(), all.end(), isModule);
            if (modules > 1) throw Failure(K::ModuleSeveral, name);
            if (modules == 1) {
                const auto &m = *std::find_if(all.begin(), all.end(), isModule);
                const QString beside = QFileInfo(m.name).path();
                QByteArray meta;
                for (const auto &e : all) if (QFileInfo(e.name).path() == beside && QFileInfo(e.name).fileName().toLower() == QLatin1String(biblemodule::metadataName)) { meta = zip.data(e); break; }
                return finished(biblemodule::read(zip.data(m), meta, info.completeBaseName()));
            }
            std::sort(all.begin(), all.end(), [](const ZipEntry &a, const ZipEntry &b) { return files::before(a.name, b.name); });
            for (const auto &e : all) if (extensions().contains(QFileInfo(e.name).suffix().toLower())) { sign.check(); parts.append({e.name, zip.data(e)}); }
        } else parts.append({name, d});
    }
    Bible out;
    out.name = info.completeBaseName();
    std::optional<QString> title;
    QList<Bible::Book> usfm;
    bool isKnown = false;
    for (const auto &[n, d] : parts) {
        sign.check();
        const auto k = kind(d);
        if (!k) continue;
        isKnown = true;
        auto text = [&, name = n, data = d] { const auto t = decodeText(data); if (!t) throw Failure(K::BibleUnknown, name); return *t; };
        switch (*k) {
        case Kind::Osis: merge(out, OsisReader().read(d)); break;
        case Kind::Zefania: merge(out, ZefaniaReader().read(d)); break;
        case Kind::Simple: merge(out, SimpleReader().read(d)); break;
        case Kind::SoftProjector: merge(out, softProjector(text())); break;
        case Kind::Usfm: { const auto r = UsfmReader(text()).read(); usfm += r.books; if (!title) title = r.title; break; }
        }
    }
    if (!usfm.isEmpty()) merge(out, {title.value_or(QString()), {}, {}, usfm});
    if (parts.isEmpty()) throw Failure(K::BibleUnknown, name);
    if (out.verseCount() == 0) throw Failure(isKnown ? K::BibleEmpty : K::BibleUnknown, name);
    return finished(out);
}

} // namespace amvon
