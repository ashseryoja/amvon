#include "RichText.h"
#include "CodePage.h"
#include <QReadWriteLock>
#include <cmath>

// Rich Text Format as the Mac writes it (that is what .pro files hold), and as Word and WordPad put it on the clipboard.
// Where a reading is a matter of taste, it is the Mac's: tests/Render/golden/rtf holds what the Mac app reads.

namespace amvon {
namespace {

// MARK: Colours
double curve(double v) { const double a = std::abs(v); return std::copysign(a <= 0.0031308 ? a * 12.92 : 1.055 * std::pow(a, 1 / 2.4) - 0.055, v); }
double straight(double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); }
ProColor mixed(const double (&m)[3][3], const double (&c)[3], double alpha)
{
    double o[3];
    for (int i = 0; i < 3; ++i) o[i] = qBound(0.0, curve(m[i][0] * c[0] + m[i][1] * c[1] + m[i][2] * c[2]), 1.0);
    return {o[0], o[1], o[2], alpha};
}
/// The colours of older Mac files: gamma 1.8 and slightly other primaries.
ProColor fromGeneric(double r, double g, double b, double a)
{
    static const double m[3][3] = {{1.02524, -0.02655, 0.0013}, {0.0194, 0.94801, 0.03259}, {-0.00176, -0.00143, 1.0032}};
    const double c[3] = {std::pow(qMax(0.0, r), 1.8), std::pow(qMax(0.0, g), 1.8), std::pow(qMax(0.0, b), 1.8)};
    return mixed(m, c, a);
}
ProColor fromP3(double r, double g, double b, double a)
{
    static const double m[3][3] = {{1.22494, -0.22494, 0}, {-0.04206, 1.04206, 0}, {-0.01964, -0.07864, 1.09827}};
    const double c[3] = {straight(r), straight(g), straight(b)};
    return mixed(m, c, a);
}

// MARK: Tables shared by reading and writing
struct Number { int nfc; const char *format; };
const Number numbers[] = {{0, "{decimal}"}, {1, "{upper-roman}"}, {2, "{lower-roman}"}, {3, "{upper-alpha}"}, {4, "{lower-alpha}"}, {22, "{decimal-leading-zero}"}};
int codePage(int charset, int usual)
{
    switch (charset) {
    case 0: case 2: return 1252;
    case 77: return 10000; case 78: return 10001; case 79: return 10003; case 80: return 10008; case 81: return 10002; case 83: return 10005; case 84: return 10004; case 85: return 10006; case 86: return 10081; case 87: return 10021; case 88: return 10029; case 89: return 10007;
    case 128: return 932; case 129: return 949; case 130: return 1361; case 134: return 936; case 136: return 950;
    case 161: return 1253; case 162: return 1254; case 163: return 1258; case 177: return 1255; case 178: return 1256; case 186: return 1257;
    case 204: return 1251; case 222: return 874; case 238: return 1250; case 254: return 437; case 255: return 850;
    default: return usual;
    }
}
/// The tabs new text on the Mac starts with: they mean the same as none in our own values.
bool areUsual(const QList<ParagraphStyle::Tab> &t)
{
    if (t.size() != 12) return false;
    for (int i = 0; i < 12; ++i) if (t[i].alignment != 0 || std::abs(t[i].position - 28 * (i + 1)) > 0.01) return false;
    return true;
}

// MARK: Reading
class Reader {
public:
    explicit Reader(const QByteArray &data) : d(data) {}
    RichText read()
    {
        while (i < d.size() && (d[i] == ' ' || d[i] == '\r' || d[i] == '\n')) ++i;
        if (d.mid(i, 5) != "{\\rtf") return {};
        isCocoa = d.left(400).contains("\\cocoartf");
        interval = isCocoa ? 0 : 36;
        stack.append(State());
        while (i < d.size() && !stack.isEmpty()) {
            const char c = d[i++];
            if (c == '{') { flush(); stack.append(stack.last()); stack.last().isNew = true; pending = 0; }
            else if (c == '}') { flush(); close(); pending = 0; if (stack.size() <= 1) break; }
            else if (c == '\\') control();
            else if (c == '\r' || c == '\n') {}
            else if (c == '\t') letters(QStringLiteral("\t"));
            else byte(uchar(c));
        }
        flush();
        return out;
    }

private:
    enum class Place { Body, Skip, Fonts, Colors, Expanded, Lists, Level, Marker, LevelText, Overrides, OldList, OldBefore, OldAfter };
    struct State {
        Place place = Place::Body;
        bool isNew = false, isStarred = false, bold = false, italic = false;
        int font = -1, uc = 1, oldLevel = 0;
        CharStyle c;
        ParagraphStyle p;
        int list = 0, level = 0;
        /// List of the old kind, as WordPad writes them.
        std::optional<ListStyle> old;
        double least = 0;
        State() { c.font = QStringLiteral("Helvetica"); c.size = 12; c.color = ProColor::black(); p.alignment = ProElement::Alignment::Natural; }
    };
    struct Font { QString name; int charset = 1; };
    struct Level { int nfc = 0, start = 1; QString marker, text; };
    struct List { int id = 0; QList<Level> levels; };

    const QByteArray &d;
    qsizetype i = 0;
    bool isCocoa = false;
    double interval = 0, paper = 8640;
    int ansi = 1252, usualFont = 0, pending = 0;
    QList<State> stack;
    QHash<int, Font> fonts;
    Font font;
    int fontNumber = 0;
    QList<ProColor> colors;
    QList<bool> isSet;
    struct { int r = 0, g = 0, b = 0; bool any = false; QByteArray space; QList<double> parts; } color;
    int expanded = 0;
    QList<List> lists;
    QHash<int, int> overrides;
    int overrideID = 0;
    QByteArray bytes;
    QHash<QString, QString> faces;
    RichText out;

    // Letters
    void byte(uchar c)
    {
        if (pending) { --pending; return; }
        auto &s = stack.last();
        s.isNew = false;
        if (s.place != Place::Skip) bytes.append(char(c));
    }
    void letters(const QString &t)
    {
        if (pending) { --pending; return; }
        flush();
        text(t);
    }
    void flush()
    {
        if (bytes.isEmpty()) return;
        const auto b = bytes;
        bytes.clear();
        bool plain = true;
        for (const char c : b) plain = plain && uchar(c) < 128;
        const auto &s = stack.last();
        const int charset = s.place == Place::Fonts ? font.charset : fonts.contains(s.font) ? fonts[s.font].charset : 1;
        text(plain ? QString::fromLatin1(b) : decodeCodePage(b, codePage(charset, ansi)));
    }
    void text(const QString &t)
    {
        auto &s = stack.last();
        switch (s.place) {
        case Place::Body: append(t); break;
        case Place::Fonts:
            for (const QChar c : t) {
                if (c != u';') { font.name += c; continue; }
                font.name = font.name.trimmed();
                // Windows names the letters of other languages like fonts of their own.
                for (const char *tail : {" CE", " Cyr", " Greek", " Tur", " (Hebrew)", " (Arabic)", " Baltic", " (Vietnamese)", " (Thai)"}) if (font.name.endsWith(QLatin1String(tail))) font.name.chop(qsizetype(strlen(tail)));
                fonts.insert(fontNumber, font);
                font = Font();
            }
            break;
        case Place::Colors: for (const QChar c : t) if (c == u';') endColor(); break;
        case Place::Expanded: for (const QChar c : t) if (c == u';') endExpanded(); break;
        case Place::Marker: if (auto *l = level()) l->marker += t; break;
        case Place::LevelText: if (auto *l = level()) l->text += t; break;
        case Place::OldBefore: if (stack.size() > 1 && s.old) for (auto &o : stack) if (o.old && o.place == Place::OldList) o.old->format.prepend(t); break;
        case Place::OldAfter: for (auto &o : stack) if (o.old && o.place == Place::OldList) o.old->format.append(t); break;
        default: break;
        }
    }
    void append(const QString &t)
    {
        const auto &s = stack.last();
        TextStyle x{s.c, s.p};
        x.character.font = face(s);
        if (areUsual(x.paragraph.tabs)) x.paragraph.tabs.clear();
        x.paragraph.list = s.old ? s.old : list(s);
        if (!out.runs.isEmpty() && out.runs.last().style == x) out.runs.last().length += int(t.size()); else out.runs.append({int(t.size()), x});
        out.text += t;
    }
    /// Bold and italic only add to what the name of the font says.
    QString face(const State &s)
    {
        const QString name = fonts.contains(s.font) ? fonts[s.font].name : fonts.contains(usualFont) ? fonts[usualFont].name : s.c.font;
        const QString key = name + (s.bold ? u'1' : u'0') + (s.italic ? u'1' : u'0');
        auto k = faces.constFind(key);
        if (k == faces.constEnd()) {
            QString n = fontbook::postScriptName(name);
            const bool b = fontbook::isBold(n), it = fontbook::isItalic(n);
            if ((s.bold && !b) || (s.italic && !it)) n = fontbook::withTraits(n, b || s.bold, it || s.italic);
            k = faces.insert(key, n);
        }
        return *k;
    }

    // Tables
    void endColor() { colors.append(!color.any ? ProColor::black() : isCocoa ? fromGeneric(color.r / 255.0, color.g / 255.0, color.b / 255.0, 1) : ProColor(color.r / 255.0, color.g / 255.0, color.b / 255.0)); isSet.append(color.any); color = {}; }
    void endExpanded()
    {
        const auto &p = color.parts;
        const auto v = [&](int n) { return p.value(n) / 100000.0; };
        const auto alpha = [&](int n) { return p.size() > n ? qBound(0.0, v(n), 1.0) : 1.0; };
        if (expanded < colors.size() && !color.space.isEmpty() && !p.isEmpty()) {
            auto &c = colors[expanded];
            if (color.space == "csgray" || color.space == "csgenericgray") c = ProColor(v(0), v(0), v(0), alpha(1));
            else if (p.size() >= 3 && color.space == "cssrgb") c = ProColor(qBound(0.0, v(0), 1.0), qBound(0.0, v(1), 1.0), qBound(0.0, v(2), 1.0), alpha(3));
            else if (p.size() >= 3 && color.space == "csgenericrgb") c = fromGeneric(v(0), v(1), v(2), alpha(3));
            else if (p.size() >= 3 && color.space == "cspthree") c = fromP3(v(0), v(1), v(2), alpha(3));
            else c.a = alpha(int(p.size()) - 1 >= 3 ? int(p.size()) - 1 : 99);
            isSet[expanded] = true;
        }
        ++expanded;
        color = {};
    }
    std::optional<ProColor> picked(int n) const { return n > 0 && n < colors.size() && isSet[n] ? std::optional(colors[n]) : std::nullopt; }
    Level *level() { return lists.isEmpty() || lists.last().levels.isEmpty() ? nullptr : &lists.last().levels.last(); }
    std::optional<ListStyle> list(const State &s) const
    {
        if (!s.list) return std::nullopt;
        const int id = overrides.value(s.list, s.list);
        for (const auto &l : lists) if (l.id == id && !l.levels.isEmpty()) {
            const auto &v = l.levels[qBound(0, s.level, int(l.levels.size()) - 1)];
            return ListStyle{v.marker.isEmpty() ? format(v) : v.marker, qMax(1, v.start)};
        }
        return ListStyle{};
    }
    /// Word says how a number looks by a pattern: the letters, with the number of a level where a number goes, the length of it all in front.
    static QString format(const Level &l)
    {
        if (l.nfc == 23 || l.nfc == 255) {
            for (const QChar c : l.text) switch (c.unicode()) {
                case 0xF0A7: case 0x25AA: case 0x25A0: return QStringLiteral("{square}");
                case 'o': case 0x25E6: case 0x25CB: return QStringLiteral("{circle}");
                case '-': case 0x2013: case 0x2043: return QStringLiteral("{hyphen}");
                case 0xF0FC: case 0x2713: return QStringLiteral("{check}");
                case 0x25AB: case 0xF0A8: return QStringLiteral("{box}");
                case 0x25C6: case 0xF076: return QStringLiteral("{diamond}");
                default: break;
            }
            return QStringLiteral("{disc}");
        }
        QString core = QStringLiteral("{decimal}");
        for (const auto &n : numbers) if (n.nfc == l.nfc) core = QLatin1String(n.format);
        QString before, after;
        int last = -1;
        for (int k = 1; k < l.text.size(); ++k) if (l.text[k].unicode() < 9) last = k;
        if (last < 0) return core + u'.';
        for (int k = last - 1; k > 0 && l.text[k].unicode() >= 9 && !l.text[k].isDigit(); --k) before.prepend(l.text[k]);
        for (int k = last + 1; k < l.text.size() && l.text[k] != u';'; ++k) after += l.text[k];
        // "1.2." of nested lists: only the last number is counted here.
        if (before == u".") before.clear();
        return before + core + after;
    }

    // Groups
    void close()
    {
        const auto was = stack.last();
        if (stack.size() > 1) stack.removeLast();
        auto &s = stack.last();
        if (was.place == Place::OldList && s.place != Place::OldList && was.oldLevel) { s.old = was.old; s.oldLevel = 0; }
        if (was.place == Place::Fonts && s.place != Place::Fonts && !font.name.trimmed().isEmpty()) { font.name = font.name.trimmed(); fonts.insert(fontNumber, font); font = Font(); }
        if (was.place == Place::Colors && s.place != Place::Colors && color.any) endColor();
    }
    /// The words a group can start with to say that it is not text. True when `w` was one of them.
    bool opens(const QByteArray &w)
    {
        auto &s = stack.last();
        static const QHash<QByteArray, Place> places{{"fonttbl", Place::Fonts}, {"colortbl", Place::Colors}, {"expandedcolortbl", Place::Expanded}, {"listtable", Place::Lists}, {"listoverridetable", Place::Overrides}, {"levelmarker", Place::Marker}, {"leveltext", Place::LevelText}, {"pn", Place::OldList}, {"pntxtb", Place::OldBefore}, {"pntxta", Place::OldAfter}};
        static const QSet<QByteArray> skipped{"stylesheet", "info", "pict", "object", "header", "headerl", "headerr", "headerf", "footer", "footerl", "footerr", "footerf", "footnote", "listtext", "pntext", "nonshppict", "levelnumbers", "listname", "fldinst", "xe", "tc", "tcn", "rxe", "private", "falt", "panose", "template", "upr", "bkmkstart", "bkmkend", "themedata", "comment", "NeXTGraphic", "listpicture"};
        if (w == "ud" || w == "shptxt" || w == "fldrslt") { if (w == "ud") s.place = Place::Body; return true; }
        if (const auto p = places.constFind(w); p != places.constEnd()) {
            if (s.place == Place::Skip) return true;
            s.place = *p;
            if (w == "colortbl") { colors.clear(); isSet.clear(); color = {}; }
            if (w == "expandedcolortbl") { expanded = 0; color = {}; }
            if (w == "pn") { s.old = ListStyle{QStringLiteral("{disc}"), 1}; s.oldLevel = 1; }
            return true;
        }
        if (skipped.contains(w) || s.isStarred) { s.place = Place::Skip; return true; }
        return false;
    }

    // Words
    void control()
    {
        if (i >= d.size()) return;
        const char c = d[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
            const auto from = i;
            while (i < d.size() && ((d[i] >= 'a' && d[i] <= 'z') || (d[i] >= 'A' && d[i] <= 'Z'))) ++i;
            const auto w = d.mid(from, i - from);
            const auto at = i;
            if (i < d.size() && d[i] == '-') ++i;
            while (i < d.size() && d[i] >= '0' && d[i] <= '9') ++i;
            const auto n = d.mid(at, i - at);
            if (n == "-") i = at;
            if (i < d.size() && d[i] == ' ') ++i;
            const bool has = !n.isEmpty() && n != "-";
            if (w == "bin") { i += qMax(0, n.toInt()); return; }
            if (pending && w != "u" && w != "uc") { --pending; return; }
            word(w, has, has ? n.toInt() : 0);
            return;
        }
        ++i;
        auto &s = stack.last();
        switch (c) {
        case '\'': { bool ok = false; const auto x = d.mid(i, 2); const int v = x.toInt(&ok, 16); i += 2; if (ok && x.size() == 2) byte(uchar(v)); break; }
        case '*': s.isStarred = true; break;
        case '\\': case '{': case '}': byte(uchar(c)); break;
        case '~': letters(QString(QChar(0xA0))); break;
        case '_': letters(QString(QChar(0x2011))); break;
        case '\r': if (i < d.size() && d[i] == '\n') ++i; [[fallthrough]];
        case '\n': letters(QStringLiteral("\n")); break;
        case '\t': letters(QStringLiteral("\t")); break;
        default: break; // a hyphen that only shows at the end of a line, formulas
        }
    }
    void word(const QByteArray &w, bool has, int n)
    {
        flush();
        if (stack.last().isNew || stack.last().isStarred) {
            const bool taken = opens(w);
            stack.last().isNew = stack.last().isStarred = false;
            if (taken) return;
        }
        auto &s = stack.last();
        if (w == "uc") { s.uc = qMax(0, n); return; }
        if (w == "u") { if (s.place != Place::Skip) { pending = 0; text(QString(QChar(char16_t(n)))); } pending = s.uc; return; }
        switch (s.place) {
        case Place::Skip: case Place::Marker: case Place::OldBefore: case Place::OldAfter: return;
        case Place::LevelText: return;
        case Place::Fonts: if (w == "f") { if (!font.name.trimmed().isEmpty()) { fonts.insert(fontNumber, font); } font = Font(); fontNumber = n; } else if (w == "fcharset") font.charset = n; return;
        case Place::Colors: if (w == "red") color.r = n; else if (w == "green") color.g = n; else if (w == "blue") color.b = n; else return; color.any = true; return;
        case Place::Expanded: if (w == "c") color.parts.append(n); else if (w.startsWith("cs")) color.space = w; else if (w == "alpha") { while (color.parts.size() < 3) color.parts.append(0); color.parts.append(n); } return;
        case Place::Lists: case Place::Level:
            if (w == "list") lists.append(List());
            else if (lists.isEmpty()) return;
            else if (w == "listlevel") lists.last().levels.append(Level());
            else if (w == "listid") lists.last().id = n;
            else if (auto *l = level()) { if (w == "levelnfc" || w == "levelnfcn") l->nfc = n; else if (w == "levelstartat") l->start = n; }
            return;
        case Place::Overrides: if (w == "listid") overrideID = n; else if (w == "ls") overrides.insert(n, overrideID); return;
        case Place::OldList: {
            static const QHash<QByteArray, const char *> kinds{{"pnlvlblt", "{disc}"}, {"pndec", "{decimal}"}, {"pnlcltr", "{lower-alpha}"}, {"pnucltr", "{upper-alpha}"}, {"pnlcrm", "{lower-roman}"}, {"pnucrm", "{upper-roman}"}};
            if (w == "pnstart") s.old->start = qMax(1, n); else if (const auto k = kinds.constFind(w); k != kinds.constEnd()) s.old->format = QLatin1String(*k);
            return;
        }
        case Place::Body: break;
        }
        if (!character(w, has, n, s) && !paragraph(w, has, n, s)) document(w, n);
    }
    bool character(const QByteArray &w, bool has, int n, State &s)
    {
        auto &c = s.c;
        const bool on = !has || n;
        static const QHash<QByteArray, int> lines{{"ul", 1}, {"uld", 0x101}, {"uldash", 0x201}, {"uldashd", 0x301}, {"uldashdd", 0x401}, {"uldb", 9}, {"ulth", 2}, {"ulthd", 0x102}, {"ulthdash", 0x202}, {"ulthdashd", 0x302}, {"ulthdashdd", 0x402}, {"ulw", 0x8001}, {"ulwave", 1}, {"ulhwave", 2}, {"ululdbwave", 9}, {"ulldash", 0x201}, {"ulthldash", 0x202}, {"ulhair", 1}};
        if (const auto l = lines.constFind(w); l != lines.constEnd()) { c.underline = on ? *l : 0; return true; }
        if (w == "par" || w == "sect" || w == "page" || w == "row" || w == "column") letters(QStringLiteral("\n"));
        else if (w == "line") letters(QString(QChar::LineSeparator));
        else if (w == "tab" || w == "cell" || w == "nestcell") letters(QStringLiteral("\t"));
        else if (w == "emdash") letters(QStringLiteral("—")); else if (w == "endash") letters(QStringLiteral("–")); else if (w == "bullet") letters(QStringLiteral("•"));
        else if (w == "lquote") letters(QStringLiteral("‘")); else if (w == "rquote") letters(QStringLiteral("’")); else if (w == "ldblquote") letters(QStringLiteral("“")); else if (w == "rdblquote") letters(QStringLiteral("”"));
        else if (w == "emspace") letters(QString(QChar(0x2003))); else if (w == "enspace") letters(QString(QChar(0x2002))); else if (w == "qmspace") letters(QString(QChar(0x2005)));
        else if (w == "zwj") letters(QString(QChar(0x200D))); else if (w == "zwnj") letters(QString(QChar(0x200C))); else if (w == "ltrmark") letters(QString(QChar(0x200E))); else if (w == "rtlmark") letters(QString(QChar(0x200F)));
        else if (w == "f") s.font = n;
        else if (w == "fs") c.size = has ? qMax(0.5, n / 2.0) : 12;
        else if (w == "fsmilli") c.size = qMax(0.5, n / 1000.0);
        else if (w == "cf") c.color = picked(n).value_or(ProColor::black());
        else if (w == "cb") c.background = isCocoa && n == 1 ? std::nullopt : isCocoa && n == 0 ? std::optional(ProColor::black()) : picked(n);
        else if (w == "b") s.bold = on; else if (w == "i") s.italic = on;
        else if (w == "ulnone") c.underline = 0; else if (w == "ulstyle") c.underline = n; else if (w == "ulc") c.underlineColor = picked(n);
        else if (w == "strike") { c.strike = on ? 1 : 0; if (!on) c.strikeColor.reset(); } else if (w == "striked") c.strike = on ? 9 : 0; else if (w == "strikestyle") c.strike = n; else if (w == "strikec") c.strikeColor = picked(n);
        else if (w == "expnd") c.kern = n / 4.0; else if (w == "expndtw") c.kern = n / 20.0;
        else if (w == "strokewidth") c.strokeWidth = n / 20.0; else if (w == "strokec") c.strokeColor = picked(n);
        else if (w == "up") c.baseline = (has ? n : 6) / 2.0; else if (w == "dn") c.baseline = -(has ? n : 6) / 2.0;
        else if (w == "super") c.superscript = has ? n : 1; else if (w == "sub") c.superscript = -(has ? n : 1); else if (w == "nosupersub") c.superscript = 0;
        else if (w == "obliqueness") c.obliqueness = n / 2000.0; else if (w == "expansion") c.expansion = n / 2000.0; else if (w == "CocoaLigature") c.ligatures = n != 0;
        else if (w == "plain") { c = State().c; s.font = usualFont; s.bold = s.italic = false; }
        else return false;
        return true;
    }
    bool paragraph(const QByteArray &w, bool has, int n, State &s)
    {
        auto &p = s.p;
        using A = ProElement::Alignment;
        if (w == "pard") { p = ParagraphStyle(); p.alignment = A::Left; p.tabInterval = interval; p.direction = 1; s.list = s.level = 0; s.old.reset(); tab = 0; }
        else if (w == "qc") p.alignment = A::Center; else if (w == "ql") p.alignment = A::Left; else if (w == "qr") p.alignment = A::Right; else if (w == "qj" || w == "qd") p.alignment = A::Justified;
        else if (w == "pardirnatural") p.direction = 0; else if (w == "ltrpar") p.direction = 1; else if (w == "rtlpar") p.direction = 2;
        else if (w == "fi") p.firstIndent = p.headIndent + n / 20.0;
        else if (w == "li") { const double first = p.firstIndent - p.headIndent; p.headIndent = n / 20.0; p.firstIndent = p.headIndent + first; }
        // The Mac counts from the edge of a page here, so its files hold for a paragraph that ends 30 points before the edge what it reads as one 402 points wide.
        else if (w == "ri") p.tailIndent = isCocoa ? (n ? (paper - n) / 20.0 : 0) : n > 0 ? -n / 20.0 : 0;
        else if (w == "sl") {
            const double v = n / 20.0;
            // Exactly 1000 has always meant "as high as the letters are".
            s.least = n == 1000 ? 0 : v; p.lineHeightMultiple = 0;
            p.minLineHeight = std::abs(s.least); p.maxLineHeight = v < 0 ? -v : 0;
        }
        else if (w == "slmult") { if (n) { p.lineHeightMultiple = std::abs(s.least) / 12; p.minLineHeight = p.maxLineHeight = 0; } }
        else if (w == "slminimum") p.minLineHeight = n / 20.0;
        else if (w == "slmaximum") p.maxLineHeight = n / 20.0;
        else if (w == "slleading") p.lineSpacing = n / 20.0;
        else if (w == "sb") p.spacingBefore = n / 20.0; else if (w == "sa") p.spacing = n / 20.0;
        else if (w == "tx") { p.tabs.append({n / 20.0, tab}); tab = 0; }
        else if (w == "tql") tab = 0; else if (w == "tqr") tab = 1; else if (w == "tqc") tab = 2; else if (w == "tqdec") tab = 3;
        else if (w == "pardeftab") p.tabInterval = n / 20.0;
        else if (w == "ls") s.list = n; else if (w == "ilvl") s.level = n;
        else return false;
        return true;
    }
    void document(const QByteArray &w, int n)
    {
        if (w == "ansicpg") ansi = n; else if (w == "mac") ansi = 10000; else if (w == "pc") ansi = 437; else if (w == "pca") ansi = 850;
        else if (w == "deff") { usualFont = n; stack.last().font = n; }
        else if (w == "deftab") interval = n / 20.0;
    }
    int tab = 0;
};

// MARK: Writing
QByteArray number(qint64 n) { return QByteArray::number(n); }
qint64 twips(double v) { return qRound64(v * 20); }
QByteArray words(QStringView t)
{
    QByteArray o;
    for (const QChar c : t) {
        const auto u = c.unicode();
        if (u == '\n' || u == '\r') o += "\\\n";
        else if (u == '\\' || u == '{' || u == '}') { o += '\\'; o += char(u); }
        else if (u == '\t' || (u >= 32 && u < 127)) o += char(u);
        else if (u >= 127) o += "\\uc0\\u" + number(u) + ' ';
    }
    return o;
}
class Writer {
public:
    explicit Writer(const RichText &t) : t(t) {}
    QByteArray write()
    {
        QByteArray body;
        body.reserve(t.text.size() * 8 + 256);
        prepareLists();
        const auto all = t.paragraphs();
        int run = 0, start = 0;
        std::optional<ParagraphStyle> last;
        for (int n = 0; n < all.size(); ++n) {
            const auto [from, length] = all[n];
            for (int at = from; at < from + length;) {
                while (run < t.runs.size() && start + t.runs[run].length <= at) start += t.runs[run++].length;
                if (run >= t.runs.size()) break;
                const auto &s = t.runs[run].style;
                // Like the Mac: a paragraph has the style of its first letter.
                if (at == from) {
                    if (!last || !(*last == s.paragraph)) { body += "\\pard" + paragraph(s.paragraph) + "\\partightenfactor0\n"; if (s.paragraph.list) body += "\\ls" + number(listOf[n]) + "\\ilvl0"; body += "\n"; last = s.paragraph; }
                    else if (s.paragraph.list && n > 0 && listOf[n] != listOf[n - 1]) body += "\\ls" + number(listOf[n]) + "\\ilvl0\n";
                }
                body += character(s.character);
                if (at == from && s.paragraph.list) body += "{\\listtext\t" + words(RichText::marker(*s.paragraph.list, numberOf[n])) + "\t}";
                const int end = qMin(from + length, start + t.runs[run].length);
                body += words(QStringView(t.text).mid(at, end - at));
                at = end;
            }
        }
        QByteArray o = "{\\rtf1\\ansi\\ansicpg1252\\cocoartf2822\n\\cocoatextscaling0\\cocoaplatform0{\\fonttbl";
        for (int n = 0; n < fonts.size(); ++n) { o += "\\f" + number(n) + "\\fnil\\fcharset0 "; for (const QChar c : fonts[n]) if (c != u';') o += words(QStringView(&c, 1)); o += ';'; }
        // The first colour is what paper would be. Ours start with the second.
        o += "}\n{\\colortbl;\\red255\\green255\\blue255;";
        for (const auto &c : colors) o += "\\red" + number(qRound(qBound(0.0, c.r, 1.0) * 255)) + "\\green" + number(qRound(qBound(0.0, c.g, 1.0) * 255)) + "\\blue" + number(qRound(qBound(0.0, c.b, 1.0) * 255)) + ';';
        o += "}\n{\\*\\expandedcolortbl;;";
        for (const auto &c : colors) { o += "\\cssrgb"; for (const double v : {c.r, c.g, c.b}) o += "\\c" + number(qRound(v * 100000)); if (c.a < 1) o += "\\c" + number(qRound(c.a * 100000)); o += ';'; }
        o += "}\n" + listTables();
        return o + body + '}';
    }

private:
    const RichText &t;
    QStringList fonts;
    QList<ProColor> colors;
    std::optional<CharStyle> now;
    int strokeNow = 0, underlineNow = 0, strikeNow = 0;
    /// By paragraph: which list it is in (from 1), and its number there.
    QList<int> listOf, numberOf;
    QList<ListStyle> lists;

    int color(const ProColor &c) { auto n = colors.indexOf(c); if (n < 0) { n = colors.size(); colors.append(c); } return int(n) + 2; }
    void prepareLists()
    {
        int n = 0;
        std::optional<ListStyle> before;
        for (const auto &[from, length] : t.paragraphs()) {
            const auto l = t.styleAt(from).paragraph.list;
            if (!l) { listOf.append(0); numberOf.append(0); n = 0; before.reset(); continue; }
            if (before != l) lists.append(*l);
            listOf.append(int(lists.size())); numberOf.append(qMax(1, l->start) + n);
            ++n; before = l;
        }
    }
    QByteArray listTables() const
    {
        if (lists.isEmpty()) return {};
        QByteArray o = "{\\*\\listtable", over;
        for (int n = 0; n < lists.size(); ++n) {
            const auto &l = lists[n];
            const QByteArray id = number(n + 1);
            int nfc = 23;
            QString before, after;
            for (const auto &k : numbers) if (const auto at = l.format.indexOf(QLatin1String(k.format)); at >= 0) { nfc = k.nfc; before = l.format.left(at); after = l.format.mid(at + qsizetype(strlen(k.format))); break; }
            const auto hex = [](int v) { return "\\'" + QByteArray::number(v, 16).rightJustified(2, '0'); };
            QByteArray text, places;
            if (nfc == 23) { const auto m = RichText::marker(l, 1); text = hex(int(m.size())) + words(m); } else { text = hex(int(before.size() + 1 + after.size())) + words(before) + "\\'00" + words(after); places = hex(int(before.size()) + 1); }
            o += "{\\list\\listtemplateid" + id + "\\listhybrid{\\listlevel\\levelnfc" + number(nfc) + "\\levelnfcn" + number(nfc) + "\\leveljc0\\leveljcn0\\levelfollow0\\levelstartat" + number(qMax(1, l.start)) + "\\levelspace360\\levelindent0{\\*\\levelmarker " + words(l.format)
                + "}{\\leveltext\\leveltemplateid" + id + text + ";}{\\levelnumbers" + places + ";}\\fi-360\\li720\\lin720 }{\\listname ;}\\listid" + id + '}';
            over += "{\\listoverride\\listid" + id + "\\listoverridecount0\\ls" + id + '}';
        }
        return o + "}\n{\\*\\listoverridetable" + over + "}\n";
    }
    static QByteArray paragraph(const ParagraphStyle &p)
    {
        QByteArray o;
        if (p.tabs.isEmpty() && p.tabInterval == 0) for (int n = 1; n <= 12; ++n) o += "\\tx" + number(560 * n);
        for (const auto &x : p.tabs) { static const char *const kinds[] = {"", "\\tqr", "\\tqc", "\\tqdec"}; o += kinds[qBound(0, x.alignment, 3)]; o += "\\tx" + number(twips(x.position)); }
        if (p.tabInterval != 0) o += "\\pardeftab" + number(twips(p.tabInterval));
        if (p.headIndent != 0) o += "\\li" + number(twips(p.headIndent));
        if (p.firstIndent != p.headIndent) o += "\\fi" + number(twips(p.firstIndent - p.headIndent));
        if (p.tailIndent != 0) o += "\\ri" + number(p.tailIndent < 0 ? twips(-p.tailIndent) : 8640 - twips(p.tailIndent));
        if (p.lineHeightMultiple != 0) o += "\\sl" + number(qRound64(p.lineHeightMultiple * 240)) + "\\slmult1";
        else if (p.minLineHeight != 0 && p.minLineHeight == p.maxLineHeight) o += "\\sl" + number(-twips(p.minLineHeight));
        else if (p.minLineHeight != 0 && twips(p.minLineHeight) != 1000) o += "\\sl" + number(twips(p.minLineHeight));
        if ((p.lineHeightMultiple != 0 || p.maxLineHeight != 0 || twips(p.minLineHeight) == 1000) && p.minLineHeight != 0 && !(p.lineHeightMultiple == 0 && p.minLineHeight == p.maxLineHeight)) o += "\\slminimum" + number(twips(p.minLineHeight));
        if (p.maxLineHeight != 0 && !(p.lineHeightMultiple == 0 && p.minLineHeight == p.maxLineHeight)) o += "\\slmaximum" + number(twips(p.maxLineHeight));
        if (p.lineSpacing != 0) o += "\\slleading" + number(twips(p.lineSpacing));
        if (p.spacingBefore != 0) o += "\\sb" + number(twips(p.spacingBefore));
        if (p.spacing != 0) o += "\\sa" + number(twips(p.spacing));
        o += p.direction == 0 ? "\\pardirnatural" : p.direction == 2 ? "\\rtlpar" : "";
        switch (p.alignment) { case ProElement::Alignment::Center: o += "\\qc"; break; case ProElement::Alignment::Right: o += "\\qr"; break; case ProElement::Alignment::Justified: o += "\\qj"; break; case ProElement::Alignment::Natural: if (p.direction == 2) o += "\\qr"; break; default: break; }
        return o;
    }
    /// What changes from the letters before, in the order the Mac writes it. Everything starts with a space, which readers swallow.
    QByteArray character(const CharStyle &c)
    {
        const CharStyle was = now.value_or(CharStyle());
        const bool first = !now;
        QByteArray o;
        if (first || c.font != was.font) {
            auto n = fonts.indexOf(c.font);
            if (n < 0) { n = fonts.size(); fonts.append(c.font); }
            const bool b = fontbook::isBold(c.font), i = fontbook::isItalic(c.font), hadB = !first && fontbook::isBold(was.font), hadI = !first && fontbook::isItalic(was.font);
            o += "\n\\f" + number(n) + (i != hadI ? i ? "\\i" : "\\i0" : "") + (b != hadB ? b ? "\\b" : "\\b0" : "");
        }
        if (first || c.size != was.size) {
            const double half = c.size * 2;
            o += "\\fs" + number(qint64(std::floor(half + 1e-6)));
            if (std::abs(half - std::round(half)) > 1e-4) o += "\\fsmilli" + number(qRound64(c.size * 1000));
        }
        if (!o.isEmpty()) o += ' ';
        if (first || c.color != was.color) o += "\\cf" + number(color(c.color)) + ' ';
        if (c.background != was.background) o += "\\cb" + number(c.background ? color(*c.background) : 1) + ' ';
        if (c.kern != was.kern) o += "\\kerning1\\expnd" + number(qRound64(c.kern * 4)) + "\\expndtw" + number(twips(c.kern)) + '\n';
        if (c.baseline != was.baseline) o += (c.baseline < 0 ? "\\dn" : "\\up") + number(qRound64(std::abs(c.baseline) * 2)) + ' ';
        if (c.superscript != was.superscript) { o += c.superscript > 0 ? "\\super" : c.superscript < 0 ? "\\sub" : "\\nosupersub"; if (std::abs(c.superscript) > 1) o += number(std::abs(c.superscript)); o += ' '; }
        if (c.strokeWidth != was.strokeWidth) o += (c.strokeWidth > 0 ? "\\outl" : "\\outl0") + QByteArray("\\strokewidth") + number(twips(c.strokeWidth)) + ' ';
        lineColor(o, "\\strokec", c.strokeColor, c.strokeWidth != 0, c.color, strokeNow);
        if (c.underline != was.underline) o += underline(c.underline) + ' ';
        lineColor(o, "\\ulc", c.underlineColor, c.underline != 0, c.color, underlineNow);
        if (c.strike != was.strike) { if ((was.strike & 0xF) == 9) o += "\\striked0 "; o += !c.strike ? QByteArray("\\strike0") : c.strike == 9 ? QByteArray("\\striked1") : c.strike == 1 ? QByteArray("\\strike") : "\\strike\\strikestyle" + number(c.strike); o += ' '; }
        if (!c.strike) strikeNow = 0;
        lineColor(o, "\\strikec", c.strikeColor, c.strike != 0, c.color, strikeNow);
        if (c.obliqueness != was.obliqueness) o += "\\obliqueness" + number(qRound64(c.obliqueness * 2000)) + ' ';
        if (c.expansion != was.expansion) o += "\\expansion" + number(qRound64(c.expansion * 2000)) + ' ';
        if (c.ligatures != was.ligatures) o += c.ligatures ? "\\CocoaLigature1 " : "\\CocoaLigature0 ";
        now = c;
        return o;
    }
    /// Such a colour stays until another one comes, so a line that has none of its own after one that had gets the colour of the letters.
    void lineColor(QByteArray &o, const char *word, const std::optional<ProColor> &c, bool isThere, const ProColor &letters, int &now)
    {
        const int want = c ? color(*c) : isThere && now ? color(letters) : now;
        if (want != now) o += word + number(want) + ' ';
        now = want;
    }
    static QByteArray underline(int v)
    {
        const int weight = v & 0xF, pattern = v >> 8 & 7;
        if (!weight) return "\\ulnone";
        if (v == 0x8001) return "\\ulw";
        if (v == 9) return "\\uldb";
        if (v & 0x8000 || weight == 9) return (weight == 9 ? "\\uldb \\ulstyle" : weight == 2 ? "\\ulth \\ulstyle" : "\\ul \\ulstyle") + number(v);
        static const char *const thin[] = {"\\ul", "\\uld", "\\uldash", "\\uldashd", "\\uldashdd"}, *const thick[] = {"\\ulth", "\\ulthd", "\\ulthdash", "\\ulthdashd", "\\ulthdashdd"};
        return (weight == 2 ? thick : thin)[qMin(pattern, 4)];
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
    if (cache.size() >= 4000) cache.clear();
    cache.insert(rtf, t);
    return t;
}
QByteArray RichText::rtf() const { return Writer(*this).write(); }

} // namespace amvon
