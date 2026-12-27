#include "Fontbook.h"
#include <QPainterPath>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QMutex>
#include <QSet>
#include <QThreadStorage>
#include <QtEndian>
#include <atomic>
#include <mutex>

namespace amvon::fontbook {
#ifndef Q_OS_WIN
QHash<QString, QStringList> systemPlaces() { return {}; }
#endif
namespace {
#ifdef Q_OS_WIN
constexpr bool isWindows = true;
#else
constexpr bool isWindows = false;
#endif

// MARK: What is known about fonts that may be missing
struct Fact { const char *name, *family, *style; int weight; bool isItalic; double ascent, descent, leading, width; };
const Fact facts[] = {
#include "FontFacts.inc"
};
/// Close relatives, best first. What comes first is the beginning of a family name, small and without spaces. Not every Windows has every font, so each line ends with one it always has.
struct Relatives { const char *start, *families; };
const Relatives relatives[] = {
    {"helvetica", "Arial"}, {"arialrounded", "Arial Rounded MT Bold|Segoe UI"}, {"arialnarrow", "Arial Narrow|Bahnschrift Condensed|Bahnschrift SemiCondensed|Arial"}, {"arial", "Arial"}, {"sfpro", "Segoe UI Variable Display|Segoe UI Variable Text|Segoe UI"}, {"sanfrancisco", "Segoe UI Variable Display|Segoe UI Variable Text|Segoe UI"}, {".sf", "Segoe UI Variable Display|Segoe UI Variable Text|Segoe UI"}, {"sfmono", "Cascadia Mono|Consolas"}, {"sfcompact", "Segoe UI Variable Display|Segoe UI"},
    {"avenirnextcondensed", "Bahnschrift Condensed|Bahnschrift SemiCondensed|Arial Narrow|Segoe UI"}, {"avenir", "Segoe UI Variable Display|Segoe UI"}, {"futura", "Century Gothic|Segoe UI"}, {"centurygothic", "Futura|Segoe UI"}, {"gillsans", "Gill Sans MT|Gill Sans|Candara|Segoe UI"}, {"optima", "Candara|Segoe UI"}, {"lucidagrande", "Lucida Sans Unicode|Lucida Grande|Segoe UI"}, {"lucidasans", "Lucida Sans Unicode|Lucida Grande|Segoe UI"}, {"geneva", "Verdana"}, {"galvji", "Verdana"},
    {"din", "Bahnschrift|Segoe UI"}, {"bahnschrift", "DIN Alternate|Bahnschrift|Segoe UI"}, {"skia", "Candara|Segoe UI"}, {"ptsansnarrow", "Arial Narrow|Bahnschrift Condensed|Arial"}, {"ptsans", "Segoe UI"}, {"ptserif", "Cambria|Georgia"}, {"ptmono", "Consolas"}, {"muktamahee", "Segoe UI"}, {"sukhumvit", "Leelawadee UI|Segoe UI"}, {"thonburi", "Leelawadee UI|Segoe UI"},
    {"menlo", "Consolas"}, {"monaco", "Consolas"}, {"andalemono", "Lucida Console|Consolas"}, {"consolas", "Consolas|Menlo"}, {"cascadia", "Consolas|Menlo"}, {"couriernew", "Courier New"}, {"courier", "Courier New"}, {"americantypewriter", "Rockwell|Courier New|Georgia"}, {"rockwell", "Rockwell|Sitka Text|Georgia"},
    {"timesnewroman", "Times New Roman"}, {"times", "Times New Roman"}, {"baskerville", "Baskerville Old Face|Georgia"}, {"bigcaslon", "Constantia|Georgia"}, {"bodoni", "Bodoni MT|Times New Roman"}, {"didot", "Bodoni MT|Times New Roman"}, {"charter", "Cambria|Charter|Georgia"}, {"cochin", "Constantia|Georgia"}, {"hoeflertext", "Constantia|Georgia"}, {"palatino", "Palatino Linotype|Palatino|Georgia"}, {"stix", "Cambria|Times New Roman"}, {"garamond", "Garamond|Constantia|Georgia"}, {"ebgaramond", "Garamond|Constantia|Georgia"},
    {"cambria", "Cambria|Charter|Georgia"}, {"constantia", "Constantia|Georgia"}, {"sitka", "Constantia|Georgia"}, {"newyork", "Constantia|Georgia"}, {"playfair", "Constantia|Georgia"}, {"merriweather", "Cambria|Georgia"}, {"robotoslab", "Rockwell|Georgia"}, {"notoserif", "Cambria|Georgia"},
    {"markerfelt", "Segoe Print|Comic Sans MS"}, {"noteworthy", "Segoe Print|Comic Sans MS"}, {"bradleyhand", "Bradley Hand ITC|Segoe Print|Comic Sans MS"}, {"chalkduster", "Segoe Print|Comic Sans MS"}, {"chalkboard", "Comic Sans MS"}, {"brushscript", "Brush Script MT|Segoe Script|Gabriola"}, {"snellroundhand", "Segoe Script|Gabriola"}, {"signpainter", "Segoe Script|Gabriola"}, {"applechancery", "Gabriola|Segoe Script"}, {"zapfino", "Gabriola|Segoe Script"}, {"trattatello", "Gabriola|Segoe Print"}, {"segoeprint", "Segoe Print|Noteworthy"}, {"segoescript", "Segoe Script|Snell Roundhand"}, {"inkfree", "Ink Free|Bradley Hand|Segoe Print"}, {"gabriola", "Gabriola|Apple Chancery"},
    {"copperplate", "Copperplate Gothic Light|Times New Roman"}, {"papyrus", "Papyrus|Segoe Print|Georgia"}, {"luminari", "Gabriola|Georgia"}, {"herculanum", "Papyrus|Segoe Print|Georgia"}, {"phosphate", "Impact"}, {"impact", "Impact"}, {"krungthep", "Arial Black|Segoe UI"}, {"silom", "Arial Black|Segoe UI"}, {"academyengraved", "Times New Roman"},
    {"applesdgothic", "Malgun Gothic|Segoe UI"}, {"malgungothic", "Malgun Gothic|Apple SD Gothic Neo"}, {"hiraginomin", "Yu Mincho|MS Mincho|Times New Roman"}, {"hiragino", "Yu Gothic UI|Yu Gothic|Meiryo|Segoe UI"}, {"yugothic", "Yu Gothic|Hiragino Sans"}, {"meiryo", "Meiryo|Hiragino Sans"}, {"pingfang", "Microsoft YaHei UI|Microsoft YaHei|Segoe UI"}, {"heiti", "Microsoft YaHei UI|Microsoft YaHei|Segoe UI"}, {"microsoftyahei", "Microsoft YaHei|PingFang SC"}, {"songti", "SimSun|NSimSun|Times New Roman"}, {"simsun", "SimSun|Songti SC"},
    {"tahoma", "Tahoma|Verdana"}, {"verdana", "Verdana"}, {"georgia", "Georgia"}, {"trebuchet", "Trebuchet MS|Segoe UI"}, {"comicsans", "Comic Sans MS"}, {"sylfaen", "Sylfaen|Georgia"},
};
const char *const plain = "Segoe UI Variable Text|Segoe UI|Helvetica Neue|Arial";
/// Where signs come from that a font does not have, by the blocks they stand in. The first that is installed and has the sign is taken.
struct Block { char32_t from, to; const char *families; };
const Block blocks[] = {
    {0x0530, 0x058F, "Noto Sans Armenian|Segoe UI|Arial|Sylfaen|Tahoma"}, {0xFB13, 0xFB17, "Noto Sans Armenian|Segoe UI|Sylfaen"}, {0x0590, 0x05FF, "Lucida Grande|Segoe UI|Arial"}, {0x0600, 0x08FF, "Geeza Pro|Segoe UI|Arial"}, {0xFB50, 0xFEFF, "Geeza Pro|Segoe UI|Arial"},
    {0x0900, 0x0DFF, "Kohinoor Devanagari|Kohinoor Bangla|Tamil Sangam MN|Kohinoor Telugu|Nirmala UI|Nirmala Text"}, {0x0E00, 0x0E7F, "Thonburi|Leelawadee UI|Tahoma"}, {0x0E80, 0x0EFF, "Lao Sangam MN|Leelawadee UI"}, {0x0F00, 0x0FFF, "Kailasa|Microsoft Himalaya"}, {0x1000, 0x109F, "Myanmar Sangam MN|Myanmar Text"},
    {0x10A0, 0x10FF, "Helvetica|Segoe UI|Sylfaen"}, {0x1C90, 0x1CBF, "Helvetica|Segoe UI|Sylfaen"}, {0x1100, 0x11FF, "Apple SD Gothic Neo|Malgun Gothic"}, {0x1200, 0x139F, "Kefa III|Ebrima|Nyala"}, {0x13A0, 0x13FF, "Plantagenet Cherokee|Gadugi"}, {0x1780, 0x17FF, "Khmer Sangam MN|Leelawadee UI|Khmer UI"}, {0x1800, 0x18AF, "Mongolian Baiti"},
    {0x3000, 0x30FF, "Hiragino Sans|Yu Gothic UI|Yu Gothic|Meiryo|MS Gothic|Microsoft YaHei"}, {0x3130, 0x318F, "Apple SD Gothic Neo|Malgun Gothic"}, {0xAC00, 0xD7AF, "Apple SD Gothic Neo|Malgun Gothic"}, {0x31F0, 0x4DBF, "PingFang SC|Microsoft YaHei UI|Microsoft YaHei|SimSun|Yu Gothic"}, {0x4E00, 0x9FFF, "PingFang SC|Microsoft YaHei UI|Microsoft YaHei|SimSun|Yu Gothic"}, {0xF900, 0xFAFF, "PingFang SC|Microsoft YaHei UI|Microsoft YaHei|SimSun"}, {0xFF00, 0xFFEF, "Hiragino Sans|Yu Gothic UI|Yu Gothic|Microsoft YaHei"}, {0x20000, 0x3FFFF, "PingFang SC|SimSun-ExtB|Microsoft YaHei"},
    {0x2070, 0x218F, "Helvetica|Segoe UI|Arial|Lucida Grande|STIX Two Math|Cambria Math|Segoe UI Symbol"}, {0x2190, 0x21FF, "Lucida Grande|Segoe UI|Segoe UI Symbol|Arial"}, {0x2200, 0x22FF, "Apple Symbols|Segoe UI Symbol|Cambria Math"}, {0x2300, 0x27BF, "Lucida Grande|Zapf Dingbats|Hiragino Sans|Apple Symbols|Segoe UI Symbol|Segoe UI Emoji"}, {0x2800, 0x28FF, "Apple Braille|Segoe UI Symbol"}, {0x2900, 0x2BFF, "Apple Symbols|Segoe UI Symbol|Cambria Math"},
    {0x1D400, 0x1D7FF, "STIX Two Math|Cambria Math"}, {0x1F000, 0x1FAFF, "Apple Color Emoji|Segoe UI Emoji|Segoe UI Symbol"}, {0xE0000, 0xE0FFF, "Apple Color Emoji|Segoe UI Emoji"},
};
const char *const usual = "Helvetica|Lucida Grande|Segoe UI|Arial|Times New Roman|Segoe UI Symbol|Segoe UI Historic|Arial Unicode MS|Apple Symbols";
const char *const pictures = "Apple Color Emoji|Segoe UI Emoji|Segoe UI Symbol";

QString key(const QString &s) { QString o; o.reserve(s.size()); for (const QChar c : s) if (c != u' ' && c != u'-' && c != u'_') o += c.toLower(); return o; }

// MARK: Tables of a font file
int u16(const QByteArray &t, qsizetype at) { return at >= 0 && at + 2 <= t.size() ? qFromBigEndian<quint16>(t.constData() + at) : 0; }
int s16(const QByteArray &t, qsizetype at) { return qint16(u16(t, at)); }
QString nameOf(const QByteArray &t, int wanted)
{
    const int count = u16(t, 2), base = u16(t, 4);
    QString best;
    int rank = 0;
    for (int n = 0; n < count; ++n) {
        const int r = 6 + n * 12, system = u16(t, r), language = u16(t, r + 4);
        if (u16(t, r + 6) != wanted) continue;
        const auto d = t.mid(base + u16(t, r + 10), u16(t, r + 8));
        const int now = system == 3 ? language == 0x409 ? 4 : 2 : system == 0 ? 3 : 1;
        if (now <= rank) continue;
        QString s;
        if (system == 1) s = QString::fromLatin1(d); else for (qsizetype i = 0; i + 1 < d.size(); i += 2) s += QChar(u16(d, i));
        if (!s.isEmpty()) { best = s; rank = now; }
    }
    return best;
}

// MARK: Installed fonts
struct Installed { QString name, full, family, style; QStringList others; int weight = 400; bool isItalic = false, isNarrow = false; QList<double> coordinates; QList<quint32> axes; };
/// `axes`, `coordinates`: said as well where one file has all weights, because the name of a face alone does not set them everywhere.
QFont named(const QString &family, const QString &style, int weight, bool italic, const QList<quint32> &axes = {}, const QList<double> &coordinates = {})
{
    QFont f(family);
    f.setStyleName(style); f.setWeight(QFont::Weight(qBound(1, weight, 1000))); f.setItalic(italic);
    f.setPixelSize(designSize); f.setHintingPreference(QFont::PreferNoHinting);
    // Missing signs are looked for by `fontFor`; Qt would answer with whatever comes first.
    f.setStyleStrategy(QFont::StyleStrategy(QFont::PreferAntialias | QFont::ForceOutline));
    for (qsizetype i = 0; i < qMin(axes.size(), coordinates.size()); ++i) if (const auto tag = QFont::Tag::fromValue(axes[i])) f.setVariableAxis(*tag, float(coordinates[i]));
    return f;
}
Installed measured(const QString &family, const QString &style)
{
    Installed o;
    o.family = family; o.style = style; o.weight = QFontDatabase::weight(family, style); o.isItalic = QFontDatabase::italic(family, style) || style.contains(QLatin1String("Oblique"), Qt::CaseInsensitive) || style.contains(QLatin1String("Italic"), Qt::CaseInsensitive);
    o.isNarrow = style.contains(QLatin1String("Condensed"), Qt::CaseInsensitive) || style.contains(QLatin1String("Narrow"), Qt::CaseInsensitive) || style.contains(QLatin1String("Compressed"), Qt::CaseInsensitive);
    const auto r = QRawFont::fromFont(named(family, style, o.weight, o.isItalic));
    const auto names = r.fontTable("name"), axes = r.fontTable("fvar");
    o.name = nameOf(names, 6); o.full = nameOf(names, 4);
    if (axes.isEmpty()) return o;
    // One file with all weights: the names of its faces stand in a table of their own.
    const QString own = o.name, prefix = nameOf(names, 25), wanted = key(style);
    const int first = u16(axes, 4), axisCount = u16(axes, 8), axisSize = u16(axes, 10), count = u16(axes, 12), size = u16(axes, 14);
    const auto fixed = [&](qsizetype at) { return double(qint32(quint32(u16(axes, at)) << 16 | quint32(u16(axes, at + 2)))) / 65536; };
    for (int a = 0; a < axisCount; ++a) { o.axes.append(quint32(u16(axes, first + a * axisSize)) << 16 | quint32(u16(axes, first + a * axisSize + 2))); o.coordinates.append(fixed(first + a * axisSize + 8)); }
    bool found = false;
    for (int n = 0; n < count && !found; ++n) {
        const qsizetype at = first + axisCount * axisSize + n * size;
        const QString title = nameOf(names, u16(axes, at));
        if (key(title) != wanted && !(wanted == u"regular" && title.isEmpty())) continue;
        found = true;
        for (int a = 0; a < axisCount; ++a) o.coordinates[a] = fixed(at + 4 + a * 4);
        const QString last = QString(title).remove(u' ');
        if (size >= 4 + axisCount * 4 + 2) if (const auto s = nameOf(names, u16(axes, at + 4 + axisCount * 4)); !s.isEmpty()) { if (o.name != s) o.others.append(own + u'_' + last); o.name = s; }
        if (o.name == own && wanted != u"regular" && !own.endsWith(u'-' + last)) { o.name = (prefix.isEmpty() ? own.section(u'-', 0, 0) : prefix) + u'-' + last; o.others.append(own + u'_' + last); }
        o.full = family + u' ' + title;
    }
    return o;
}

class Book {
public:
    static Book &shared() { static Book b; return b; }
    std::atomic_int generation{0};

    QStringList families() { QMutexLocker l(&lock); start(); return keys.values(); }
    QList<Installed> faces(const QString &family) { QMutexLocker l(&lock); return load(family); }
    bool hasFamily(const QString &family) { QMutexLocker l(&lock); start(); return keys.contains(key(family)); }
    std::optional<Installed> find(const QString &name)
    {
        QMutexLocker l(&lock);
        start();
        if (const auto i = known.constFind(name); i != known.constEnd()) return *i;
        const auto r = search(name);
        known.insert(name, r);
        return r;
    }
    std::optional<Installed> best(const QString &family, int weight, bool italic, bool narrow = false)
    {
        QMutexLocker l(&lock);
        start();
        const auto k = keys.constFind(key(family));
        if (k == keys.constEnd()) return std::nullopt;
        const Installed *found = nullptr;
        double least = 1e9;
        // Between two that are equally far away the one on the same side of bold wins.
        for (const auto &f : load(*k)) { const double d = std::abs(f.weight - weight) + (f.isItalic != italic ? 1000 : 0) + (f.isNarrow != narrow ? 400 : 0) + ((f.weight >= 600) != (weight >= 600) ? 40 : 0); if (d < least) { least = d; found = &f; } }
        return found ? std::optional(*found) : std::nullopt;
    }
    Drawn drawn(const QString &name)
    {
        { QMutexLocker l(&lock); start(); if (const auto i = pictured.constFind(name); i != pictured.constEnd()) return *i; }
        const Drawn d = work(name);
        QMutexLocker l(&lock);
        pictured.insert(name, d);
        return d;
    }

private:
    QMutex lock;
    bool isStarted = false, isListed = false;
    QHash<QString, QStringList> places;
    /// Short name → name of every family.
    QMap<QString, QString> keys;
    QHash<QString, QList<Installed>> loaded;
    QHash<QString, std::optional<Installed>> known;
    QHash<QString, Drawn> pictured;

    void start()
    {
        if (isStarted) return;
        isStarted = true;
        // Fonts of single pixels, which Windows still has, cannot be drawn large.
        static const QSet<QString> pixels{QStringLiteral("Courier"), QStringLiteral("Fixedsys"), QStringLiteral("MS Sans Serif"), QStringLiteral("MS Serif"), QStringLiteral("Modern"), QStringLiteral("Roman"), QStringLiteral("Script"), QStringLiteral("Small Fonts"), QStringLiteral("System"), QStringLiteral("Terminal")};
        for (const auto &f : QFontDatabase::families()) if (!f.startsWith(u'.') && !f.startsWith(u'@') && !(isWindows && pixels.contains(f))) if (auto &k = keys[key(f)]; k.isEmpty()) k = f;
        static std::once_flag once;
        std::call_once(once, [this] {
            if (auto *app = qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
                QObject::connect(app, &QGuiApplication::fontDatabaseChanged, app, [this] { QMutexLocker l(&lock); isStarted = isListed = false; places.clear(); keys.clear(); loaded.clear(); known.clear(); pictured.clear(); ++generation; }, Qt::DirectConnection);
        });
    }
    const QList<Installed> &load(const QString &family)
    {
        auto i = loaded.find(family);
        if (i == loaded.end()) { QList<Installed> l; for (const auto &s : QFontDatabase::styles(family)) if (const auto f = measured(family, s); !f.name.isEmpty() || !f.full.isEmpty()) l.append(f); i = loaded.insert(family, l); }
        return *i;
    }
    static bool matches(const Installed &f, const QString &name) { return f.name.compare(name, Qt::CaseInsensitive) == 0 || f.others.contains(name, Qt::CaseInsensitive); }
    std::optional<Installed> search(const QString &name)
    {
        if (name.isEmpty()) return std::nullopt;
        const QString k = key(name);
        // Nearly every name starts with that of the family, so all others need not be opened.
        QStringList close;
        for (auto i = keys.constBegin(); i != keys.constEnd(); ++i) if (!i.key().isEmpty() && k.startsWith(i.key())) close.append(*i);
        std::sort(close.begin(), close.end(), [](const QString &a, const QString &b) { return a.size() > b.size(); });
        const auto look = [&](const QStringList &families) -> const Installed * {
            for (const auto &f : families) for (const auto &x : load(f)) if (matches(x, name)) return &x;
            for (const auto &f : families) for (const auto &x : load(f)) if (key(x.full) == k || key(x.family + x.style) == k) return &x;
            return nullptr;
        };
        if (const auto *x = look(close)) return *x;
        if (const auto i = keys.constFind(k); i != keys.constEnd()) {
            const Installed *usual = nullptr;
            for (const auto &x : load(*i)) if (!usual || std::abs(x.weight - 400) + (x.isItalic ? 500 : 0) + (x.isNarrow ? 500 : 0) < std::abs(usual->weight - 400) + (usual->isItalic ? 500 : 0) + (usual->isNarrow ? 500 : 0)) usual = &x;
            if (usual) return *usual;
        }
        for (const auto &f : facts) if (name == QLatin1String(f.name)) return std::nullopt;
        // To open them all takes seconds on some computers. Where the system keeps a list, that is asked.
        if (!isListed) { isListed = true; places = systemPlaces(); }
        if (!places.isEmpty()) {
            QStringList there;
            for (const auto &f : places.value(name.toLower())) if (const auto i = keys.constFind(key(f)); i != keys.constEnd() && !there.contains(*i)) there.append(*i);
            const auto *x = look(there);
            return x ? std::optional(*x) : std::nullopt;
        }
        if (const auto *x = look(keys.values())) return *x;
        return std::nullopt;
    }
    Drawn work(const QString &name);
};

struct Wish { QString family; int weight = 400; bool isItalic = false, isNarrow = false; const Fact *fact = nullptr; };
/// What a name says about a font that is not here.
Wish read(const QString &name)
{
    Wish w;
    for (const auto &f : facts) if (name == QLatin1String(f.name)) { w.fact = &f; w.family = QLatin1String(f.family); w.weight = f.weight; w.isItalic = f.isItalic; w.isNarrow = QByteArrayView(f.style).contains("Condensed"); return w; }
    for (const auto &f : facts) if (key(name) == key(QLatin1String(f.family)) && f.weight == 400 && !f.isItalic) { w.fact = &f; w.family = QLatin1String(f.family); return w; }
    const auto dash = name.indexOf(u'-');
    const QString low = key(name);
    w.family = dash > 0 ? name.left(dash) : name;
    static const std::pair<const char *, int> words[] = {{"ultralight", 200}, {"extralight", 200}, {"hairline", 100}, {"thin", 100}, {"semilight", 350}, {"demilight", 350}, {"light", 300}, {"semibold", 600}, {"demibold", 600}, {"extrabold", 800}, {"ultrabold", 800}, {"ultrablack", 900}, {"extrablack", 900}, {"bold", 700}, {"black", 900}, {"heavy", 800}, {"medium", 500}, {"demi", 600}};
    // The name of a family may hold such a word too: "Franklin Gothic Medium". Behind a dash it is sure.
    for (const auto &[word, weight] : words) if ((dash > 0 ? key(name.mid(dash)) : low).contains(QLatin1String(word))) { w.weight = weight; break; }
    w.isItalic = low.contains(QLatin1String("italic")) || low.contains(QLatin1String("oblique")) || name.endsWith(QLatin1String("It"));
    w.isNarrow = low.contains(QLatin1String("condensed")) || low.contains(QLatin1String("narrow")) || low.contains(QLatin1String("cond"));
    return w;
}

QThreadStorage<QHash<QString, QRawFont>> raws;
QThreadStorage<int> rawsFrom;

const char *const letters = "the quick brown fox jumps over the lazy dog The Quick Brown Fox Jumps Over The Lazy Dog";
double averageWidth(const QRawFont &r)
{
    const auto a = r.advancesForGlyphIndexes(r.glyphIndexesForString(QLatin1String(letters)));
    double sum = 0;
    for (const auto &p : a) sum += p.x();
    return a.isEmpty() ? 0 : sum / double(a.size());
}
void measure(Drawn &d, const QRawFont &r)
{
    const auto head = r.fontTable("head"), hhea = r.fontTable("hhea"), post = r.fontTable("post"), os2 = r.fontTable("OS/2");
    const double em = u16(head, 18) ? u16(head, 18) : designSize;
    if (hhea.size() >= 10) { d.ascent = s16(hhea, 4) / em; d.descent = std::abs(s16(hhea, 6)) / em; d.leading = qMax(0, s16(hhea, 8)) / em; }
    if (d.ascent == 0 && d.descent == 0) { if (os2.size() >= 74) { d.ascent = s16(os2, 68) / em; d.descent = std::abs(s16(os2, 70)) / em; d.leading = qMax(0, s16(os2, 72)) / em; } else { d.ascent = r.ascent() / designSize; d.descent = r.descent() / designSize; d.leading = r.leading() / designSize; } }
    if (post.size() >= 12) { d.underline = s16(post, 8) / em; d.underlineHeight = s16(post, 10) / em; }
    // The Mac strikes words out in the middle of the small letters, as thick as it underlines them.
    d.strikeHeight = d.underlineHeight;
    if (u16(os2, 0) >= 2 && os2.size() >= 88 && s16(os2, 86) > 0) d.strike = s16(os2, 86) / em / 2; else if (const auto x = r.glyphIndexesForString(QStringLiteral("x")); !x.isEmpty()) d.strike = -r.pathForGlyph(x.first()).boundingRect().top() / designSize / 2;
}
Drawn from(const Installed &f) { Drawn d; d.family = f.family; d.style = f.style; d.name = f.name; d.weight = f.weight; d.isItalic = f.isItalic; d.coordinates = f.coordinates; d.axes = f.axes; return d; }

Drawn Book::work(const QString &name)
{
    if (const auto f = find(name)) { Drawn d = from(*f); d.isExact = true; measure(d, QRawFont::fromFont(named(d.family, d.style, d.weight, d.isItalic, d.axes, d.coordinates))); return d; }
    const Wish w = read(name);
    QStringList families{w.family};
    const QString k = key(w.family);
    bool isKnown = false;
    for (const auto &r : relatives) if (k.startsWith(QLatin1String(r.start))) { families += QString::fromLatin1(r.families).split(u'|'); isKnown = true; break; }
    if (!isKnown) for (const char *serif : {"serif", "roman", "antiqua", "garamond", "minion", "book"}) if (k.contains(QLatin1String(serif)) && !k.contains(QLatin1String("sans"))) { families += {QStringLiteral("Cambria"), QStringLiteral("Georgia")}; break; }
    const auto last = QString::fromLatin1(plain).split(u'|');
    std::optional<Installed> found;
    const auto off = [&](const Installed &f) { return std::abs(f.weight - w.weight) + (f.isItalic != w.isItalic ? 100 : 0); };
    // A relative without a face of about this weight gives way to the next one, but any relative is better than just any font.
    for (const auto &list : {families, last}) {
        for (const auto &f : list) if (const auto b = best(f, w.weight, w.isItalic, w.isNarrow); b && (!found || off(*b) < off(*found) - 120)) { found = b; if (off(*b) <= 150) break; }
        if (found && (off(*found) <= 250 || w.weight >= 600)) break;
    }
    if (!found) { for (const auto &f : this->families()) if (const auto b = best(f, w.weight, w.isItalic); b) { found = b; break; } }
    if (!found) return {};
    Drawn d = from(*found);
    const auto r = QRawFont::fromFont(named(d.family, d.style, d.weight, d.isItalic, d.axes, d.coordinates));
    measure(d, r);
    if (w.isItalic && !d.isItalic) d.slant = 0.2;
    if (w.fact) {
        d.ascent = w.fact->ascent / 1000; d.descent = w.fact->descent / 1000; d.leading = w.fact->leading / 1000;
        if (const double own = averageWidth(r); own > 0) d.stretch = qBound(0.85, w.fact->width / own, 1.18);
    }
    return d;
}
}

// MARK: For the layout
Drawn drawn(const QString &name) { return Book::shared().drawn(name); }
QFont design(const QString &name) { const auto d = drawn(name); return named(d.family, d.style, d.weight, d.isItalic, d.axes, d.coordinates); }
QRawFont raw(const QString &name)
{
    const int now = generation();
    if (!rawsFrom.hasLocalData() || rawsFrom.localData() != now) { raws.setLocalData({}); rawsFrom.setLocalData(now); }
    auto &all = raws.localData();
    auto i = all.find(name);
    if (i == all.end()) i = all.insert(name, QRawFont::fromFont(design(name)));
    return *i;
}
int generation() { return Book::shared().generation; }
QString fontFor(const QString &name, char32_t c, bool isPicture)
{
    if (!isPicture && raw(name).supportsCharacter(uint(c))) return name;
    static QHash<std::pair<QString, char32_t>, QString> known;
    static QMutex lock;
    static int from = 0;
    const std::pair<QString, char32_t> k{name + (isPicture ? u"!" : u""), c};
    { QMutexLocker l(&lock); if (from != generation()) { known.clear(); from = generation(); } if (const auto i = known.constFind(k); i != known.constEnd()) return *i; }
    const auto d = drawn(name);
    QString found;
    const auto look = [&](const char *families) {
        for (const auto &f : QString::fromLatin1(families).split(u'|')) { const auto b = Book::shared().best(f, d.weight, d.isItalic); if (b && raw(b->name).supportsCharacter(uint(c))) { found = b->name; return true; } }
        return false;
    };
    if (!isPicture || !look(pictures)) {
        bool done = false;
        for (const auto &b : blocks) if (c >= b.from && c <= b.to) done = done || look(b.families);
        if (!done) look(usual);
    }
    QMutexLocker l(&lock);
    known.insert(k, found);
    return found;
}

// MARK: For everybody
QFont font(const QString &name, double size)
{
    QFont f = design(name);
    f.setPixelSize(qMax(1, qRound(size)));
    return f;
}
bool isInstalled(const QString &name) { return Book::shared().find(name).has_value(); }
QStringList families() { auto l = Book::shared().families(); std::sort(l.begin(), l.end(), [](const QString &a, const QString &b) { return a.compare(b, Qt::CaseInsensitive) < 0; }); return l; }
QList<Face> faces(const QString &family)
{
    QList<Face> o;
    for (const auto &f : Book::shared().faces(family)) if (!f.name.isEmpty()) o.append({f.style, f.name});
    return o;
}
QString familyOf(const QString &name) { const auto f = Book::shared().find(name); return f ? f->family : read(name).family; }
QString styleOf(const QString &name) { const auto f = Book::shared().find(name); if (f) return f->style; const auto w = read(name); return w.fact ? QString::fromLatin1(w.fact->style) : QString(); }
QString postScriptName(const QString &name)
{
    if (const auto f = Book::shared().find(name); f && !f->name.isEmpty()) return f->name;
    for (const auto &f : facts) if (key(name) == key(QLatin1String(f.family) + (qstrcmp(f.style, "Regular") ? QLatin1String(f.style) : QLatin1String()))) return QLatin1String(f.name);
    return name;
}
QString withTraits(const QString &name, bool bold, bool italic)
{
    if (isBold(name) == bold && isItalic(name) == italic) return name;
    const auto weight = [&](int now) { return bold ? now >= 600 ? now : 700 : now >= 600 ? 400 : now; };
    if (const auto f = Book::shared().find(name)) {
        const auto b = Book::shared().best(f->family, weight(f->weight), italic, f->isNarrow);
        return b && b->isItalic == italic && (b->weight >= 600) == bold && !b->name.isEmpty() ? b->name : name;
    }
    const auto w = read(name);
    const Fact *found = nullptr;
    int least = 1 << 20;
    if (w.fact) for (const auto &f : facts) if (qstrcmp(f.family, w.fact->family) == 0 && f.isItalic == italic && (f.weight >= 600) == bold) { const int d = std::abs(f.weight - weight(w.weight)) + (QByteArrayView(f.style).contains("Condensed") != w.isNarrow ? 400 : 0); if (d < least) { least = d; found = &f; } }
    return found ? QString::fromLatin1(found->name) : name;
}
bool isBold(const QString &name) { const auto f = Book::shared().find(name); return (f ? f->weight : read(name).weight) >= 600; }
bool isItalic(const QString &name) { const auto f = Book::shared().find(name); return f ? f->isItalic : read(name).isItalic; }

} // namespace amvon::fontbook
