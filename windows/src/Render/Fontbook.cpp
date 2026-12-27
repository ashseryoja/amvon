#include "Fontbook.h"
#include "Design/Fonts.h"
#include <QPainterPath>
#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QMutex>
#include <QSet>
#include <QThreadStorage>
#include <QtEndian>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <initializer_list>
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
/// `family`, `style`: how people know the face. `face`, `faceStyle`, `faceWeight`: under what `QFontDatabase` gives it. The two differ for fonts with all weights in one file:
/// there every weight is the same face with other numbers for its axes, because Windows takes such a file apart into families as it likes ("Unbounded Variable Black").
struct Installed { QString name, full, family, style, face, faceStyle; int faceWeight = 400; QStringList others; int weight = 400; bool isItalic = false, isNarrow = false; QList<double> coordinates; QList<quint32> axes; };
QFont named(const QString &face, const QString &style, int weight, bool italic, const QList<quint32> &axes = {}, const QList<double> &coordinates = {})
{
    QFont f(face);
    f.setStyleName(style); f.setWeight(QFont::Weight(qBound(1, weight, 1000))); f.setItalic(italic);
    f.setPixelSize(designSize); f.setHintingPreference(QFont::PreferNoHinting);
    // Missing signs are looked for by `fontFor`; Qt would answer with whatever comes first.
    f.setStyleStrategy(QFont::StyleStrategy(QFont::PreferAntialias | QFont::ForceOutline));
    for (qsizetype i = 0; i < qMin(axes.size(), coordinates.size()); ++i) if (const auto tag = QFont::Tag::fromValue(axes[i])) f.setVariableAxis(*tag, float(coordinates[i]));
    return f;
}
QFont named(const Drawn &d) { return named(d.face, d.faceStyle, d.faceWeight, d.isItalic, d.axes, d.coordinates); }

/// A table of the font that comes with the program, from its own file.
QByteArray ownTable(const char *tag)
{
    static const QByteArray file = [] { QFile f(QStringLiteral(":/amvon/fonts/Unbounded.ttf")); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }();
    for (int n = 0; n < u16(file, 4); ++n) {
        const qsizetype at = 12 + n * 16;
        if (file.mid(at, 4) == tag) return file.mid(qsizetype(qFromBigEndian<quint32>(file.constData() + at + 8)), qsizetype(qFromBigEndian<quint32>(file.constData() + at + 12)));
    }
    return {};
}
QString familyIn(const QByteArray &names) { const auto s = nameOf(names, 16); return s.isEmpty() ? nameOf(names, 1) : s; }
bool says(const QString &style, std::initializer_list<const char *> words) { return std::any_of(words.begin(), words.end(), [&](const char *w) { return style.contains(QLatin1String(w), Qt::CaseInsensitive); }); }
bool isSlanted(const QString &style) { return says(style, {"Oblique", "Italic"}); }
bool isTight(const QString &style) { return says(style, {"Condensed", "Narrow", "Compressed"}); }

/// The faces of a file with all weights, as the file itself lists them: their names, and where each sets the axes. `from` is any of its faces that Qt knows.
QList<Installed> facesIn(const QByteArray &names, const QByteArray &axes, const Installed &from)
{
    const int first = u16(axes, 4), axisCount = u16(axes, 8), axisSize = u16(axes, 10), count = u16(axes, 12), size = u16(axes, 14);
    const auto fixed = [&](qsizetype at) { return double(qint32(quint32(u16(axes, at)) << 16 | quint32(u16(axes, at + 2)))) / 65536; };
    const QString own = nameOf(names, 6), prefix = nameOf(names, 25);
    Installed usual = from;
    usual.axes.clear(); usual.coordinates.clear();
    for (int a = 0; a < axisCount; ++a) { const qsizetype at = first + a * axisSize; usual.axes.append(quint32(u16(axes, at)) << 16 | quint32(u16(axes, at + 2))); usual.coordinates.append(fixed(at + 8)); }
    QList<Installed> l;
    for (int n = 0; n < count; ++n) {
        const qsizetype at = first + axisCount * axisSize + n * size;
        const QString given = nameOf(names, u16(axes, at)), title = given.isEmpty() ? QStringLiteral("Regular") : given, last = QString(title).remove(u' ');
        Installed o = usual;
        o.name = own; o.style = title; o.full = from.family + u' ' + title;
        for (int a = 0; a < axisCount; ++a) o.coordinates[a] = fixed(at + 4 + a * 4);
        // Where the file gives a face no name for programs, the Mac makes one: "Skia-Regular_Light-Extended". Files hold that one. Others are made the way Adobe describes it: "Skia-LightExtended".
        const QString said = size >= 4 + axisCount * 4 + 2 ? nameOf(names, u16(axes, at + 4 + axisCount * 4)) : QString();
        const QString made = own + u'_' + QString(title).replace(u' ', u'-');
        if (!said.isEmpty()) o.name = said; else if (key(title) != u"regular" && !own.endsWith(u'-' + last)) o.name = made;
        if (o.name != own) o.others = QStringList{made, own + u'_' + last, (prefix.isEmpty() ? own.section(u'-', 0, 0) : prefix) + u'-' + last};
        o.isItalic = from.isItalic || isSlanted(title); o.isNarrow = isTight(title);
        // Old fonts of the Mac count weights from 0 to 3; there the system knows better.
        o.weight = QFontDatabase::styles(from.face).contains(title) ? QFontDatabase::weight(from.face, title) : from.weight;
        for (int a = 0; a < axisCount; ++a) if (const double most = fixed(first + a * axisSize + 12); most > 10) {
            if (o.axes[a] == 0x77676874) o.weight = qRound(o.coordinates[a]);
            if (o.axes[a] == 0x77647468) o.isNarrow = o.isNarrow || o.coordinates[a] < 90;
        }
        l.append(o);
    }
    if (l.isEmpty()) { usual.name = own; l.append(usual); }
    return l;
}

class Book {
public:
    static Book &shared() { static Book b; return b; }
    std::atomic_int generation{0};

    QStringList families() { QMutexLocker l(&lock); start(); return keys.values(); }
    QList<Installed> faces(const QString &family) { QMutexLocker l(&lock); start(); return load(family); }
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
        int then = 0;
        { QMutexLocker l(&lock); start(); then = startedFor; if (const auto i = pictured.constFind(name); i != pictured.constEnd()) return *i; }
        const Drawn d = work(name);
        QMutexLocker l(&lock);
        if (startedFor == then) pictured.insert(name, d);
        return d;
    }

private:
    QMutex lock;
    /// The `generation` all below belongs to.
    int startedFor = -1;
    bool isListed = false;
    /// The family of the font that comes with the program.
    QString own;
    QHash<QString, QStringList> places;
    /// Short name → name of every family.
    QMap<QString, QString> keys;
    QHash<QString, QList<Installed>> loaded;
    QHash<QString, std::optional<Installed>> known;
    QHash<QString, Drawn> pictured;

    void start()
    {
        static std::once_flag once;
        // Only counted here and done with at the next question: whoever tells this holds a lock of Qt that others wait for while they hold ours.
        std::call_once(once, [this] { if (auto *app = qobject_cast<QGuiApplication *>(QCoreApplication::instance())) QObject::connect(app, &QGuiApplication::fontDatabaseChanged, app, [this] { ++generation; }, Qt::DirectConnection); });
        const int now = generation;
        if (startedFor == now) return;
        startedFor = now; isListed = false;
        places.clear(); keys.clear(); loaded.clear(); known.clear(); pictured.clear(); own.clear();
        // Fonts of single pixels, which Windows still has, cannot be drawn large.
        static const QSet<QString> pixels{QStringLiteral("Courier"), QStringLiteral("Fixedsys"), QStringLiteral("MS Sans Serif"), QStringLiteral("MS Serif"), QStringLiteral("Modern"), QStringLiteral("Roman"), QStringLiteral("Script"), QStringLiteral("Small Fonts"), QStringLiteral("System"), QStringLiteral("Terminal")};
        for (const auto &f : QFontDatabase::families()) if (!f.startsWith(u'.') && !f.startsWith(u'@') && !(isWindows && pixels.contains(f))) if (auto &k = keys[key(f)]; k.isEmpty()) k = f;
        if (Fonts::display().isEmpty()) return;
        // Ours is one family, whatever the system makes of it.
        own = familyIn(ownTable("name"));
        const QString k = key(own);
        if (k.isEmpty()) return;
        for (auto i = keys.begin(); i != keys.end();) if (i.key().startsWith(k)) i = keys.erase(i); else ++i;
        keys.insert(k, own);
    }
    const QList<Installed> &load(const QString &family)
    {
        if (const auto i = loaded.constFind(family); i != loaded.constEnd()) return *i;
        QList<Installed> l;
        if (!own.isEmpty() && family == own) return *loaded.insert(family, facesIn(ownTable("name"), ownTable("fvar"), some(Fonts::display(), own)));
        struct File { QByteArray names, axes; Installed from; };
        QHash<QString, File> files;
        QStringList order;
        for (const auto &s : QFontDatabase::styles(family)) {
            if (isWindows && !QFontDatabase::isSmoothlyScalable(family, s)) continue;
            Installed o;
            o.family = o.face = family; o.style = o.faceStyle = s; o.weight = o.faceWeight = QFontDatabase::weight(family, s); o.isItalic = QFontDatabase::italic(family, s) || isSlanted(s); o.isNarrow = isTight(s);
            const auto r = QRawFont::fromFont(named(family, s, o.weight, o.isItalic));
            const auto names = r.fontTable("name"), axes = r.fontTable("fvar");
            o.name = nameOf(names, 6); o.full = nameOf(names, 4);
            if (axes.isEmpty()) { l.append(o); continue; }
            // Of the faces of one file the one nearest to regular stands for all: the system thickens a light face that is asked to be bold.
            const auto i = files.find(o.name);
            if (i == files.end()) { files.insert(o.name, {names, axes, o}); order.append(o.name); } else if (std::abs(o.weight - 400) < std::abs(i->from.weight - 400)) i->from = o;
        }
        for (const auto &name : std::as_const(order)) {
            auto &f = files[name];
            // "Bahnschrift Light" is what Windows calls a part of the family "Bahnschrift" for old programs.
            const QString base = familyIn(f.names), b = key(base), k = key(family);
            const bool isPart = !b.isEmpty() && k != b && k.startsWith(b) && keys.contains(b);
            if (isPart) f.from.family = keys.value(b);
            auto all = facesIn(f.names, f.axes, f.from);
            if (isPart) {
                const QString rest = k.mid(b.size());
                for (const bool exactly : {true, false}) {
                    QList<Installed> fitting;
                    for (const auto &x : std::as_const(all)) if (exactly ? key(x.style) == rest : key(x.style).startsWith(rest)) fitting.append(x);
                    if (!fitting.isEmpty()) { all = fitting; break; }
                }
            }
            l += all;
        }
        return *loaded.insert(family, l);
    }
    /// The face of a family that is nearest to regular, under the family name `shown`.
    static Installed some(const QString &family, const QString &shown)
    {
        Installed o;
        o.family = shown; o.face = family;
        int least = 1 << 20;
        for (const auto &s : QFontDatabase::styles(family)) if (const int w = QFontDatabase::weight(family, s); std::abs(w - 400) < least) { least = std::abs(w - 400); o.style = o.faceStyle = s; o.weight = o.faceWeight = w; }
        return o;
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
        // The family may be longer than the name says: "Inter-Bold" of "Inter Variable".
        QStringList longer;
        if (const auto stem = key(name.section(u'-', 0, 0)); stem.size() > 3) for (auto i = keys.lowerBound(stem); i != keys.end() && i.key().startsWith(stem); ++i) if (!close.contains(*i)) longer.append(*i);
        if (const auto *x = look(longer)) return *x;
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
QByteArray tableOf(const Drawn &d, const QRawFont &r, const char *tag) { const auto t = r.fontTable(tag); return t.isEmpty() && !Fonts::display().isEmpty() && d.face == Fonts::display() ? ownTable(tag) : t; }
void measure(Drawn &d, const QRawFont &r)
{
    const auto head = tableOf(d, r, "head"), hhea = tableOf(d, r, "hhea"), post = tableOf(d, r, "post"), os2 = tableOf(d, r, "OS/2");
    const double em = u16(head, 18) ? u16(head, 18) : designSize;
    if (hhea.size() >= 10) { d.ascent = s16(hhea, 4) / em; d.descent = std::abs(s16(hhea, 6)) / em; d.leading = qMax(0, s16(hhea, 8)) / em; }
    if (d.ascent == 0 && d.descent == 0) { if (os2.size() >= 74) { d.ascent = s16(os2, 68) / em; d.descent = std::abs(s16(os2, 70)) / em; d.leading = qMax(0, s16(os2, 72)) / em; } else { d.ascent = r.ascent() / designSize; d.descent = r.descent() / designSize; d.leading = r.leading() / designSize; } }
    if (post.size() >= 12) { d.underline = s16(post, 8) / em; d.underlineHeight = s16(post, 10) / em; }
    // The Mac strikes words out in the middle of the small letters, as thick as it underlines them.
    d.strikeHeight = d.underlineHeight;
    if (u16(os2, 0) >= 2 && os2.size() >= 88 && s16(os2, 86) > 0) d.strike = s16(os2, 86) / em / 2; else if (const auto x = r.glyphIndexesForString(QStringLiteral("x")); !x.isEmpty()) d.strike = -r.pathForGlyph(x.first()).boundingRect().top() / designSize / 2;
}
Drawn from(const Installed &f) { Drawn d; d.family = f.family; d.style = f.style; d.face = f.face; d.faceStyle = f.faceStyle; d.faceWeight = f.faceWeight; d.name = f.name; d.weight = f.weight; d.isItalic = f.isItalic; d.coordinates = f.coordinates; d.axes = f.axes; return d; }

Drawn Book::work(const QString &name)
{
    if (const auto f = find(name)) { Drawn d = from(*f); d.isExact = true; measure(d, QRawFont::fromFont(named(d))); return d; }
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
    const auto r = QRawFont::fromFont(named(d));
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
QFont design(const QString &name) { const auto d = drawn(name); return named(d); }
QRawFont raw(const QString &name)
{
    const int now = generation();
    if (!rawsFrom.hasLocalData() || rawsFrom.localData() != now) { raws.setLocalData({}); rawsFrom.setLocalData(now); }
    auto &all = raws.localData();
    auto i = all.find(name);
    if (i == all.end()) i = all.insert(name, QRawFont::fromFont(design(name)));
    return *i;
}
QByteArray table(const QString &name, const char *tag) { return tableOf(drawn(name), raw(name), tag); }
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
