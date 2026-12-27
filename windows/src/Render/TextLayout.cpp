#include "Fontbook.h"
#include <QMutex>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QReadWriteLock>
#include <QTextBoundaryFinder>
#include <QTextLayout>
#include <cmath>

// Lines of text as the Mac app sets them. Qt only shapes the letters, once and at a size where nothing is rounded; where lines break,
// how high they are and where they stand is decided here by the Mac's rules (tests/Render/golden/layouts.json holds what it makes of many texts):
// - A line is as high as its font says: ascent and descent rounded to whole points, plus the gap. Old Helvetica, Times and Courier get a fifth more above.
// - The font is the one the text asks for, also where another one lends the letters, so words in other languages do not push lines apart.
// - Multiples and limits change the space above the letters; the gap comes on top, then the line spacing, which the last line does not have.
// - Spaces at the end of a line hang over: they neither make it break nor move it.

namespace amvon {
namespace {

// MARK: Faces
/// What letters of one font are drawn with. Outlines are kept: every size of every slide uses the same.
struct Face {
    QString name;
    fontbook::Drawn font;
    bool isPicture = false;
    std::shared_ptr<const fontbook::Kerning> kerning;
    QReadWriteLock lock;
    QHash<quint64, QPainterPath> outlines;
    struct Picture { QImage image; QRectF place; };
    QHash<quint32, Picture> pictures;

    /// In thousandths of the size.
    double advance(quint32 glyph) const { const auto a = fontbook::raw(name).advancesForGlyphIndexes({glyph}); return a.isEmpty() ? 0 : a.first().x(); }
    /// 1000 units to the size of the font, y down. `more`: how much heavier its strokes are, in the same units.
    QPainterPath outline(quint32 glyph, int more = 0)
    {
        const quint64 key = quint64(glyph) << 32 | quint32(more);
        { QReadLocker l(&lock); if (const auto i = outlines.constFind(key); i != outlines.constEnd()) return *i; }
        QPainterPath p;
        if (more) {
            p = outline(glyph);
            QPainterPathStroker s;
            s.setWidth(more); s.setJoinStyle(Qt::MiterJoin); s.setCurveThreshold(0.05);
            const auto edge = s.createStroke(p);
            // Both have to turn the same way round, or they would cut holes into each other.
            if (area(p) * area(edge) < 0) p = p.toReversed();
            p.setFillRule(Qt::WindingFill);
            p.addPath(edge);
        } else p = fontbook::raw(name).pathForGlyph(glyph);
        p.setFillRule(Qt::WindingFill);
        QWriteLocker l(&lock);
        if (outlines.size() > 6000) outlines.clear();
        outlines.insert(key, p);
        return p;
    }
    static double area(const QPainterPath &p)
    {
        double sum = 0;
        for (const auto &polygon : p.toSubpathPolygons()) for (qsizetype i = 0; i + 1 < polygon.size(); ++i) sum += polygon[i].x() * polygon[i + 1].y() - polygon[i + 1].x() * polygon[i].y();
        return sum;
    }
    /// Signs with colours of their own, as emoji, big enough for most screens. `place` as in `outline`.
    Picture picture(quint32 glyph)
    {
        { QReadLocker l(&lock); if (const auto i = pictures.constFind(glyph); i != pictures.constEnd()) return *i; }
        constexpr int size = 256, side = 384, left = 48, base = 300;
        auto f = fontbook::raw(name);
        f.setPixelSize(size);
        Picture o{QImage(side, side, QImage::Format_ARGB32_Premultiplied), QRectF(-left, -base, side, side)};
        o.image.fill(Qt::transparent);
        QGlyphRun run;
        run.setRawFont(f); run.setGlyphIndexes({glyph}); run.setPositions({QPointF()});
        QPainter p(&o.image);
        p.setPen(Qt::white);
        p.drawGlyphRun(QPointF(left, base), run);
        p.end();
        constexpr double k = 1000.0 / size;
        o.place = QRectF(-left * k, -base * k, side * k, side * k);
        QWriteLocker l(&lock);
        pictures.insert(glyph, o);
        return o;
    }
};
std::shared_ptr<Face> face(const QString &name)
{
    static QMutex lock;
    static QHash<QString, std::shared_ptr<Face>> all;
    static int from = 0;
    const int now = fontbook::generation();
    QMutexLocker l(&lock);
    if (from != now) { all.clear(); from = now; }
    if (const auto i = all.constFind(name); i != all.constEnd()) return *i;
    l.unlock();
    auto f = std::make_shared<Face>();
    f->name = name; f->font = fontbook::drawn(name);
    f->isPicture = f->font.family.contains(QLatin1String("Emoji"));
    f->kerning = fontbook::Kerning::of(name);
    l.relock();
    all.insert(name, f);
    return f;
}
/// How high lines of a font are, by the name the text has.
struct Heights { double ascent = 0, descent = 0, leading = 0; };
Heights heights(const fontbook::Drawn &d, bool isOld, double size)
{
    Heights h{std::round(d.ascent * size), std::round(d.descent * size), d.leading * size};
    if (isOld) h.ascent += std::round((h.ascent + h.descent) * 0.2);
    return h;
}

// MARK: Shaping
struct Glyph { quint32 index = 0; float dx = 0, dy = 0; };
/// The smallest part of a word that is not cut: a letter with its accents, or letters that joined.
struct Cluster {
    int from = 0, length = 0, run = 0, glyph = 0, glyphs = 0;
    /// In parts of a thousandth of the size.
    float advance = 0;
    /// Where it stands among the others when the paragraph has words that run backwards.
    float place = 0;
    bool isSpace = false, isTab = false, isBreak = false, canBreak = false, isBackwards = false;
    /// A place where a word may be cut: shows a hyphen when it is.
    bool isHyphen = false;
};
struct Run { int from = 0, length = 0; TextStyle style; std::shared_ptr<Face> face, asked; bool isOld = false; };
struct Part {
    int from = 0, length = 0;       ///< line break included
    int words = 0;                  ///< without it
    bool isBackwards = false, isMixed = false;
    TextStyle style;
    QList<Run> runs;
    QList<Cluster> clusters;
    QList<Glyph> glyphs;
};
bool isJoined(char32_t c)
{
    const auto k = QChar::category(c);
    return k == QChar::Mark_NonSpacing || k == QChar::Mark_SpacingCombining || k == QChar::Mark_Enclosing || c == 0x200D || c == 0x200C || (c >= 0xFE00 && c <= 0xFE0F) || (c >= 0x1F3FB && c <= 0x1F3FF) || (c >= 0xE0020 && c <= 0xE007F);
}
bool runsBackwards(char32_t c) { const auto d = QChar::direction(c); return d == QChar::DirR || d == QChar::DirAL || d == QChar::DirAN || d == QChar::DirRLE || d == QChar::DirRLO || d == QChar::DirRLI; }
char32_t letter(const QString &t, int at, int *length)
{
    const QChar c = t[at];
    if (c.isHighSurrogate() && at + 1 < t.size() && t[at + 1].isLowSurrogate()) { *length = 2; return QChar::surrogateToUcs4(c, t[at + 1]); }
    *length = 1;
    return c.unicode();
}
/// Stretches of one font, whatever lends its letters.
void findRuns(const RichText &t, int from, int length, QList<Run> &out)
{
    t.each(from, length, [&](int at, int n, const TextStyle &s) {
        const auto asked = face(s.character.font);
        const bool isOld = asked->font.family == u"Helvetica" || [&] { const auto f = fontbook::familyOf(s.character.font); return f == u"Helvetica" || f == u"Times" || f == u"Courier"; }();
        std::shared_ptr<Face> now = asked;
        const int end = at + n;
        for (int i = at; i < end;) {
            int size = 1;
            const char32_t c = letter(t.text, i, &size);
            std::shared_ptr<Face> f = now;
            if (!isJoined(c) || i == at) {
                f = asked;
                const bool isPicture = i + size < t.text.size() && t.text[i + size].unicode() == 0xFE0F;
                if (c > 32 && c != 0xA0 && c != 0x2028 && c != 0xAD) if (const auto name = fontbook::fontFor(s.character.font, c, isPicture); !name.isEmpty() && name != s.character.font) f = face(name);
            }
            if (i == at || f != now) out.append({i, 0, s, f, asked, isOld});
            now = f;
            out.last().length += size;
            i += size;
        }
    });
}
/// `backwards`: the direction of the paragraph a line was cut from.
void shape(const RichText &t, Part &p, const std::optional<bool> &backwards = std::nullopt)
{
    QString words = t.text.mid(p.from, p.words);
    for (int i = 0, n; i < words.size(); i += n) if (runsBackwards(letter(words, i, &n))) { p.isMixed = true; break; }
    p.isBackwards = backwards.value_or(p.style.paragraph.direction == 2 || (p.style.paragraph.direction == 0 && p.isMixed && words.isRightToLeft()));
    p.isMixed = p.isMixed || p.isBackwards;
    findRuns(t, p.from, p.words, p.runs);
    const QString line = words;
    words.replace(u'\t', u' '); words.replace(QChar(0x2028), u' ');
    // Qt counts the letters behind a hidden hyphen wrong; a space without width stands in for it.
    words.replace(QChar(0xAD), QChar(0x200B));
    QList<int> cuts;
    // A second round, should letters of different looks have joined: each look then stays with its own.
    for (int round = 0; round < 2; ++round) {
        QList<QTextLayout::FormatRange> formats;
        for (int n = 0; n < p.runs.size(); ++n) {
            const auto &r = p.runs[n];
            const auto same = [&](const Run &a, const Run &b) { return a.face == b.face && a.style.character.size == b.style.character.size && (a.style.character.kern == 0) == (b.style.character.kern == 0) && a.style.character.ligatures == b.style.character.ligatures && a.style.character.superscript == b.style.character.superscript && a.style.character.baseline == b.style.character.baseline; };
            if (n && same(p.runs[n - 1], r) && !cuts.contains(r.from)) { formats.last().length += r.length; continue; }
            QTextLayout::FormatRange f;
            f.start = r.from - p.from; f.length = r.length;
            auto font = fontbook::design(r.face->name);
            font.setStyleStrategy(QFont::StyleStrategy(font.styleStrategy() | QFont::NoFontMerging));
            if (r.style.character.kern != 0 || !r.style.character.ligatures) for (const auto tag : {QFont::Tag("liga"), QFont::Tag("clig"), QFont::Tag("dlig")}) font.setFeature(tag, 0);
            f.format.setFont(font);
            // Qt would join neighbours that look the same to it.
            f.format.setProperty(QTextFormat::UserProperty + 1, n);
            formats.append(f);
        }
        p.clusters.clear(); p.glyphs.clear();
        QTextLayout layout(words, fontbook::design(p.runs.isEmpty() ? p.style.character.font : p.runs.first().face->name));
        QTextOption o;
        o.setWrapMode(QTextOption::NoWrap); o.setUseDesignMetrics(true); o.setFlags(QTextOption::IncludeTrailingSpaces); o.setTextDirection(p.isBackwards ? Qt::RightToLeft : Qt::LeftToRight);
        layout.setTextOption(o); layout.setFormats(formats); layout.setCacheEnabled(true);
        layout.beginLayout();
        auto l = layout.createLine();
        if (l.isValid()) l.setLineWidth(8000000);
        layout.endLayout();
        if (!l.isValid()) return;
        struct Put { int at; quint32 index; QPointF place; bool isBackwards; };
        QList<Put> put;
        for (const auto &g : l.glyphRuns(-1, -1, QTextLayout::RetrieveGlyphIndexes | QTextLayout::RetrieveGlyphPositions | QTextLayout::RetrieveStringIndexes)) {
            const auto index = g.glyphIndexes();
            const auto places = g.positions();
            const auto at = g.stringIndexes();
            for (int i = 0; i < index.size(); ++i) put.append({int(at.value(i)), index[i], places.value(i), g.isRightToLeft()});
        }
        std::stable_sort(put.begin(), put.end(), [](const Put &a, const Put &b) { return a.at < b.at; });
        const double base = l.y() + l.ascent(), whole = l.naturalTextWidth();
        int n = 0, run = 0;
        const auto addCluster = [&](int from, int to) {
            if (to <= from) return;
            while (run + 1 < p.runs.size() && p.runs[run].from + p.runs[run].length <= p.from + from) ++run;
            Cluster c;
            c.from = p.from + from; c.length = to - from; c.run = run; c.glyph = int(p.glyphs.size());
            // Its first letter says where it stands, accents hang on that one. Fonts of the old kind move both letters of a pair, half each:
            // a line that begins with the second must not know of it, so the way to the next letter counts, not what Qt calls the width.
            c.place = float(whole);
            bool hasBase = false;
            for (int m = n; m < put.size() && put[m].at < to; ++m) {
                const bool isBase = p.runs[run].face->advance(put[m].index) > 0;
                if (isBase && !hasBase) { c.place = float(put[m].place.x()); hasBase = true; }
                else if (isBase == hasBase) c.place = qMin(c.place, float(put[m].place.x()));
            }
            const QChar first = line[from];
            c.isTab = first == u'\t'; c.isBreak = first == QChar(0x2028);
            c.isHyphen = first.unicode() == 0xAD;
            c.isSpace = first.isSpace() && first.unicode() != 0xA0 && first.unicode() != 0x202F && !c.isTab && !c.isBreak;
            const auto &kerning = p.runs[run].face->kerning;
            for (; n < put.size() && put[n].at < to; ++n) {
                if (kerning && !p.isMixed && n + 1 < put.size() && put[n + 1].at < p.runs[run].from + p.runs[run].length - p.from) c.advance += float(kerning->between(put[n].index, put[n + 1].index));
                c.isBackwards = put[n].isBackwards;
                if (c.isSpace || c.isTab || c.isBreak || c.isHyphen) continue;
                p.glyphs.append({put[n].index, float(put[n].place.x() - c.place), float(put[n].place.y() - base)});
                ++c.glyphs;
            }
            p.clusters.append(c);
        };
        int from = 0;
        for (const auto &x : std::as_const(put)) if (x.at != from) { addCluster(from, x.at); from = x.at; }
        // Letters behind the last sign, or signs that show nothing.
        if (from < line.size()) addCluster(from, int(line.size()));
        QList<int> seen;
        for (int i = 0; i < p.clusters.size(); ++i) seen.append(i);
        if (p.isMixed) std::stable_sort(seen.begin(), seen.end(), [&](int a, int b) { return p.clusters[a].place < p.clusters[b].place; });
        for (int i = 0; i < seen.size(); ++i) {
            auto &c = p.clusters[seen[i]];
            c.advance += float(i + 1 < seen.size() ? double(p.clusters[seen[i + 1]].place) : whole) - c.place;
            if (c.isTab || c.isBreak) c.advance = 0;
            if (c.isHyphen) c.advance = 0;
        }
        // Spaces and tabs that lie in one cluster with something else would hide a place to break.
        QList<int> more;
        for (const auto &c : std::as_const(p.clusters)) for (int k = c.run + 1; k < p.runs.size() && p.runs[k].from < c.from + c.length; ++k) if (p.runs[k].from > c.from) more.append(p.runs[k].from);
        if (more.isEmpty()) break;
        cuts = more;
    }
}
/// Where lines may break. Nearly Unicode's rules, with what the Mac does differently.
void findBreaks(const QString &text, Part &p)
{
    const QString words = text.mid(p.from, p.words);
    QTextBoundaryFinder f(QTextBoundaryFinder::Line, words);
    QList<bool> can(words.size() + 1, false);
    for (auto i = f.toNextBoundary(); i >= 0; i = f.toNextBoundary()) can[i] = true;
    for (auto &c : p.clusters) c.canBreak = can.value(c.from - p.from);
}
}

// MARK: Lines
struct Shaped {
    RichText text;
    QList<Part> parts;
};
static std::shared_ptr<const Shaped> shaped(const RichText &t)
{
    auto s = std::make_shared<Shaped>();
    s->text = t;
    for (const auto &[from, length] : t.paragraphs()) {
        Part p;
        p.from = from; p.length = length; p.style = t.styleAt(from);
        p.words = length;
        while (p.words > 0 && (t.text[from + p.words - 1] == u'\n' || t.text[from + p.words - 1] == u'\r' || t.text[from + p.words - 1] == QChar::ParagraphSeparator)) --p.words;
        shape(t, p);
        findBreaks(t.text, p);
        s->parts.append(p);
    }
    return s;
}
struct TextLayout::Laid {
    /// A cluster at its place in a line, in points from the left edge of the text.
    struct Put { double x = 0, width = 0; int part = 0, cluster = 0; const Part *own = nullptr; quint32 hyphen = 0; };
    struct Row {
        int part = 0, from = 0, length = 0;
        double y = 0, height = 0, base = 0;      ///< height with the gap and the spacing behind it, without space between paragraphs
        double x = 0, width = 0;                 ///< spaces at the end included
        double limit = 0;                        ///< words end before
        double body = 0;                         ///< height without gap and spacing
        QList<Put> put;
        /// Of a line with words that run backwards: its letters, in the order they stand.
        std::shared_ptr<const Part> cut;
    };
    std::shared_ptr<const Shaped> shaped;
    double scale = 1, width = 0, height = 0;
    QList<Row> rows;

    static double advance(const Part &p, const Cluster &c, double k)
    {
        const auto &r = p.runs[c.run];
        const auto &s = r.style.character;
        return c.advance / 1000 * s.size * k * (r.face == r.asked ? r.face->font.stretch : 1) * (s.expansion != 0 ? std::exp(s.expansion) : 1) + s.kern * k;
    }
    /// The hyphen in the look of a letter, and its width.
    std::pair<quint32, double> hyphen(const Part &p, const Cluster &c) const
    {
        const auto &r = p.runs[c.run];
        const auto g = fontbook::raw(r.face->name).glyphIndexesForString(QStringLiteral("-"));
        Cluster one = c;
        one.advance = g.isEmpty() ? 0 : float(r.face->advance(g.first()));
        return {g.isEmpty() ? 0 : g.first(), advance(p, one, scale)};
    }
    void lay(bool places);
    double longest(double k) const;
};
void TextLayout::Laid::lay(bool places)
{
    const double k = scale;
    rows.clear();
    double y = 0;
    const auto &t = shaped->text;
    const int count = int(shaped->parts.size());
    // The style of the paragraph decides about lines and spaces, the letters in a line about how high it is.
    const auto finish = [&](Row &r, const Part &p, int from, int to, bool isLast, bool isEmpty) {
        const auto &s = p.style.paragraph;
        double ascent = 0, descent = 0, below = 0;
        const auto add = [&](const Run &run) {
            const auto &c = run.style.character;
            auto h = heights(run.asked->font, run.isOld, c.size * k);
            const double up = c.baseline * k + (c.superscript ? c.superscript * std::round(run.asked->font.ascent * c.size * k / 2) : 0);
            ascent = qMax(ascent, h.ascent + qMax(0.0, up)); descent = qMax(descent, h.descent + qMax(0.0, -up)); below = qMax(below, h.descent + qMax(0.0, -up) + h.leading);
        };
        if (isEmpty) {
            const auto &c = t.styleAt(qMin(from, t.length() - 1));
            Run run{0, 0, c, nullptr, face(c.character.font), false};
            const auto family = fontbook::familyOf(c.character.font);
            run.isOld = family == u"Helvetica" || family == u"Times" || family == u"Courier";
            add(run);
        } else for (int n = p.clusters[from].run; n <= p.clusters[to - 1].run; ++n) add(p.runs[n]);
        const double own = ascent + descent;
        double high = s.lineHeightMultiple > 0 ? own * s.lineHeightMultiple : own;
        if (s.maxLineHeight > 0) high = qMin(high, s.maxLineHeight * k);
        high = qMax(high, s.minLineHeight * k);
        double leading = below - descent;
        if (s.lineSpacing < 0) leading = qMax(0.0, leading + s.lineSpacing * k);
        r.y = y; r.base = y + ascent + high - own; r.body = high;
        r.height = high + qMax(0.0, leading) + (isLast ? 0 : s.lineSpacing * k);
        y += r.height;
        rows.append(r);
    };
    for (int n = 0; n < count; ++n) {
        const auto &p = shaped->parts[n];
        const auto &s = p.style.paragraph;
        if (n) y += s.spacingBefore * k;
        const bool endsText = n + 1 == count, addsLine = endsText && p.length > p.words;
        const auto &l = p.clusters;
        const double right = s.tailIndent > 0 ? s.tailIndent * k : width + s.tailIndent * k;
        const double tabScale = s.list ? k : 1;
        QList<ParagraphStyle::Tab> tabs = s.tabs;
        if (tabs.isEmpty() && s.tabInterval == 0) for (int i = 1; i <= 12; ++i) tabs.append({28.0 * i, 0});
        int at = 0;
        bool isFirst = true;
        do {
            const double left = (isFirst ? s.firstIndent : s.headIndent) * k;
            isFirst = false;
            QList<double> x;
            double w = left, words = left;
            int end = at, may = -1, before = -1, lastTab = -1;
            bool isBroken = false;
            for (; end < l.size(); ++end) {
                const auto &c = l[end];
                if (c.canBreak && end > at) may = end;
                if (c.isBreak) { x.append(w); ++end; isBroken = true; break; }
                if (c.isTab) {
                    // To the next stop. Behind the last one the line ends.
                    double stop = -1;
                    int kind = 0;
                    for (const auto &tab : std::as_const(tabs)) if (tab.position * tabScale > w + 1e-6) { stop = tab.position * tabScale; kind = tab.alignment; break; }
                    if (stop < 0 && s.tabInterval > 0) stop = (std::floor((w + 1e-6) / (s.tabInterval * k)) + 1) * s.tabInterval * k;
                    if (stop < 0 || (stop > right && end > at)) { if (end > at) { may = end; break; } stop = w; }
                    if (kind) {
                        double behind = 0;
                        for (int i = end + 1; i < l.size() && !l[i].isTab && !l[i].isBreak; ++i) behind += advance(p, l[i], k);
                        stop = qMax(w, stop - (kind == 2 ? behind / 2 : behind));
                    }
                    x.append(w);
                    w = words = stop;
                    lastTab = end;
                    continue;
                }
                const double a = advance(p, c, k);
                if (!c.isSpace && w + a > right + 0.001 && end > at) { if (may > at) end = may; break; }
                // A hidden hyphen shows at the end of a line, and has to fit.
                if (may == end && l[end - 1].isHyphen && w + hyphen(p, l[end - 1]).second > right + 0.001) may = before;
                else if (may == end) before = may;
                x.append(w);
                w += a;
                if (!c.isSpace) words = w;
            }
            const bool isEnd = end >= l.size();
            Row r;
            r.part = n; r.from = at < l.size() ? l[at].from : p.from + p.words; r.length = (isEnd ? p.from + p.length : l[end].from) - r.from;
            // What hangs over at the end counts for the width, but not for where the line stands.
            if (x.size() > end - at) { w = x[end - at]; x.resize(end - at); }
            double visible = left, full = left;
            for (int i = 0; i < x.size(); ++i) {
                const auto &c = l[at + i];
                const double a = c.isTab ? (i + 1 < x.size() ? x[i + 1] : w) - x[i] : c.isBreak ? 0 : advance(p, c, k);
                full = x[i] + a;
                if (!c.isSpace && !c.isBreak) visible = full;
            }
            const bool isCut = !isEnd && end > at && l[end - 1].isHyphen;
            if (isCut) full = visible = full + hyphen(p, l[end - 1]).second;
            auto align = s.alignment;
            using A = ProElement::Alignment;
            if (align == A::Natural) align = A::Left; // on the Mac also where words run backwards
            double shift = align == A::Center ? (right - left - (visible - left)) / 2 : align == A::Right ? right - visible : 0;
            // Space left over goes between the words, except where a paragraph or a line ends by itself.
            double each = 0;
            if (align == A::Justified && !isEnd && !isBroken) {
                int gaps = 0;
                for (int i = 0; i < x.size(); ++i) if (l[at + i].isSpace && at + i > lastTab && x[i] < visible) ++gaps;
                if (gaps) each = (right - visible) / gaps;
                if (p.isBackwards) shift = gaps ? 0 : right - visible;
            }
            // Of a line that runs backwards the spaces hang over at its left.
            r.x = left + shift - (p.isBackwards ? full - visible : 0); r.limit = right; r.width = full - left + (each != 0 ? right - visible : 0);
            if (places && p.isMixed && !x.isEmpty()) {
                // Set again by itself, because its words turn around within the line.
                auto cut = std::make_shared<Part>();
                cut->from = r.from; cut->words = cut->length = l[end - 1].from + l[end - 1].length - r.from; cut->style = p.style;
                shape(t, *cut, p.isBackwards);
                QList<int> order;
                for (int i = 0; i < cut->clusters.size(); ++i) order.append(i);
                std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return cut->clusters[a].place < cut->clusters[b].place; });
                double to = r.x;
                for (const int i : std::as_const(order)) { const double a = advance(*cut, cut->clusters[i], k) + (cut->clusters[i].isSpace ? each : 0); r.put.append({to, a, n, i, cut.get()}); to += a; }
                r.cut = cut;
            } else if (places) {
                double add = shift;
                for (int i = 0; i < x.size(); ++i) {
                    const auto &c = l[at + i];
                    const double a = c.isTab ? (i + 1 < x.size() ? x[i + 1] : w) - x[i] : c.isBreak ? 0 : advance(p, c, k);
                    const bool grows = each != 0 && c.isSpace && at + i > lastTab && x[i] < visible;
                    r.put.append({x[i] + add, a + (grows ? each : 0), n, at + i, &p, isCut && i + 1 == x.size() ? hyphen(p, c).first : 0});
                    if (grows) add += each;
                }
            }
            const bool isLast = endsText && isEnd && !addsLine && !(isBroken && isEnd);
            finish(r, p, at, end, isLast, end <= at);
            at = end;
            if (isBroken && isEnd) { // a line break that nothing follows
                Row e;
                e.part = n; e.limit = right; e.from = p.from + p.words; e.length = p.length - p.words; e.x = align == A::Center ? (left + right) / 2 : align == A::Right ? right : left;
                finish(e, p, p.from + p.words, 0, endsText && !addsLine, true);
            }
        } while (at < l.size());
        if (addsLine) {
            Row e;
            e.part = n; e.limit = right; e.from = p.from + p.length;
            const auto a = s.alignment;
            const double left = s.firstIndent * k;
            e.x = a == ProElement::Alignment::Center ? (left + right) / 2 : a == ProElement::Alignment::Right ? right : left;
            y += (s.spacing + s.spacingBefore) * k;
            finish(e, p, t.length() - 1, 0, true, true);
        } else if (!endsText) y += s.spacing * k;
    }
    height = y;
}
/// The width of the longest word: letters between spaces, as many as there are.
double TextLayout::Laid::longest(double k) const
{
    // Like the Mac: the word with the most letters, the first of those.
    double best = 0, now = 0;
    int most = 0, letters = 0;
    const auto end = [&] { if (letters > most) { most = letters; best = now; } now = 0; letters = 0; };
    for (const auto &p : shaped->parts) { for (const auto &c : p.clusters) if (c.isSpace || c.isTab || c.isBreak || shaped->text.text[c.from] == QChar(0xA0)) end(); else { now += advance(p, c, k); ++letters; } end(); }
    return best;
}

static double fitting(const std::shared_ptr<const Shaped> &s, const std::function<std::pair<double, double>(double)> &measure, const QSizeF &size, ProElement::Scaling mode, double atLeast)
{
    using S = ProElement::Scaling;
    if (s->text.isEmpty() || size.width() <= 1 || size.height() <= 1 || mode == S::None || mode == S::Container) return 1;
    const auto fits = [&](double k) { const auto [height, word] = measure(k); return height <= size.height() && word <= size.width(); };
    double lo = 0.05, hi = 1;
    if (fits(1)) { if (mode == S::FontDown) return 1; lo = 1; hi = 2; while (hi < 40 && fits(hi)) { lo = hi; hi *= 2; } }
    else if (mode == S::FontUp || atLeast >= 1) return 1;
    else if (atLeast > lo) { if (!fits(atLeast)) return atLeast; lo = atLeast; }
    for (int i = 0; i < 10; ++i) { const double k = (lo + hi) / 2; if (fits(k)) lo = k; else hi = k; }
    return lo;
}
double TextLayout::fitScale(const RichText &t, const QSizeF &size, ProElement::Scaling mode, double atLeast)
{
    if (t.isEmpty() || mode == ProElement::Scaling::None || mode == ProElement::Scaling::Container) return 1;
    Laid l;
    l.shaped = shaped(t); l.width = size.width();
    return fitting(l.shaped, [&](double k) { l.scale = k; l.lay(false); return std::pair(l.height, l.longest(k)); }, size, mode, atLeast);
}
TextLayout::TextLayout(const RichText &t, double width) : text(t)
{
    auto l = std::make_shared<Laid>();
    l->shaped = shaped(t); l->width = width;
    l->lay(true);
    height = l->height; laid = l;
    frame = area = QRectF(0, 0, width, height);
}
TextLayout::TextLayout(const ProElement &e, const RichText *override)
{
    frame = QRectF(e.frame().x, e.frame().y, qMax(0.0, e.frame().width), qMax(0.0, e.frame().height));
    const auto m = margins(e);
    area = QRectF(frame.x() + m.left, frame.y() + m.top, qMax(1.0, frame.width() - m.left - m.right), qMax(1.0, frame.height() - m.top - m.bottom));
    const auto shown = RichText::display(e, override);
    auto l = std::make_shared<Laid>();
    l->shaped = shaped(shown); l->width = area.width();
    const auto least = e.smallestText();
    scale = fitting(l->shaped, [&](double k) { l->scale = k; l->lay(false); return std::pair(l->height, l->longest(k)); }, area.size(), e.textScaling(), least ? *least / shown.biggest() : 0);
    text = shown.scaled(scale);
    l->scale = scale;
    if (const auto s = scroller(e); s.isEnabled && (s.direction == ProScroller::Direction::Left || s.direction == ProScroller::Direction::Right)) {
        l->width = 1e6;
        l->lay(false);
        double w = 0;
        for (const auto &r : std::as_const(l->rows)) w = qMax(w, r.width);
        area.setWidth(qMax(area.width(), std::ceil(w) + 1));
        l->width = area.width();
    }
    l->lay(true);
    height = l->height; laid = l;
    if (e.textScaling() == ProElement::Scaling::Container) { frame.setHeight(qMax(frame.height(), height + m.top + m.bottom)); area.setHeight(qMax(1.0, frame.height() - m.top - m.bottom)); }
    top = e.verticalAlignment() == ProElement::VerticalAlignment::Top ? area.top() : e.verticalAlignment() == ProElement::VerticalAlignment::Middle ? area.center().y() - height / 2 : area.bottom() - height;
}
double TextLayout::height_(const RichText &t, double width)
{
    if (t.isEmpty()) return 0;
    Laid l;
    l.shaped = shaped(t); l.width = width;
    l.lay(false);
    return l.height;
}
bool TextLayout::overflows(const ProElement &e)
{
    using S = ProElement::Scaling;
    const auto m = e.textScaling();
    if (!e.rtf() || !(m == S::None || m == S::FontUp || (m == S::FontDown && e.smallestText())) || scroller(e).isEnabled) return false;
    const TextLayout l(e);
    return l.height > l.area.height() + 1;
}
QList<TextLayout::Line> TextLayout::lines() const
{
    QList<Line> out;
    if (laid) for (const auto &r : laid->rows) out.append({r.from, r.length, [&] { const double a = qMax(0.0, r.x), b = qMin(r.limit, r.x + r.width); return QRectF(area.x() + a, top + r.y, qMax(0.0, b - a), r.height); }(), top + r.base});
    return out;
}
QRectF TextLayout::wordsRect() const
{
    QRectF o;
    for (const auto &l : lines()) if (!QStringView(text.text).mid(l.from, l.length).trimmed().isEmpty()) o = o.isNull() ? l.rect : o.united(l.rect);
    return o;
}

// MARK: Drawing
void TextLayout::draw(QPainter *p, bool white) const { paint(p, white ? Pass::White : Pass::All, nullptr); }
void TextLayout::drawStencil(QPainter *p, const TextFill &fill) const { paint(p, Pass::Stencil, &fill); }
void TextLayout::drawRest(QPainter *p) const { paint(p, Pass::Rest, nullptr); }
/// Core Graphics draws letters a little heavier than their outlines, most of all small light ones. Without it slides here would look thinner than on the Mac,
/// and small pictures of them harder to read. In pixels, measured there; `light`: 0 for black letters, 1 for white ones.
static double weightOf(double pixels, double light)
{
    static const double sizes[] = {8, 12, 16, 24, 32, 48, 64, 96, 128, 200, 320}, white[] = {.238, .357, .472, .554, .533, .503, .470, .410, .347, .208, 0}, black[] = {.073, .118, .151, .232, .305, .464, .470, .410, .347, .208, 0};
    const auto at = [&](const double *v) {
        if (pixels <= sizes[0]) return v[0] * pixels / sizes[0];
        for (int i = 1; i < 11; ++i) if (pixels <= sizes[i]) return v[i - 1] + (v[i] - v[i - 1]) * (pixels - sizes[i - 1]) / (sizes[i] - sizes[i - 1]);
        return 0.0;
    };
    return at(black) + (at(white) - at(black)) * light;
}
/// Lines of a thickness lie on whole points.
static double even(double v, double thick) { return std::fmod(thick, 2) == 0 ? std::round(v) : std::floor(v) + 0.5; }
/// `gaps`: where letters reach through the line, from left to right. `y`: the middle of the first line.
static void drawLine(QPainter *p, int style, double x, double width, double y, double thick, double apart, const QList<std::pair<double, double>> &gaps, const QColor &c)
{
    if (!c.alpha() || width <= 0) return;
    const int pattern = style >> 8 & 7;
    const auto one = [&](double at) {
        double from = x;
        const auto piece = [&](double to) {
            if (to <= from) return;
            if (!pattern) { p->fillRect(QRectF(from, at - thick / 2, to - from, thick), c); return; }
            static const QList<double> patterns[] = {{}, {3, 3}, {10, 5}, {10, 3, 3, 3}, {10, 3, 3, 3, 3, 3}};
            QPen pen(c, thick, Qt::CustomDashLine, Qt::FlatCap);
            auto dash = patterns[qMin(pattern, 4)];
            if ((style & 0xF) == 2) for (auto &d : dash) d /= 2;
            pen.setDashPattern(dash); pen.setDashOffset((from - x) / thick);
            p->setPen(pen);
            p->drawLine(QPointF(from, at), QPointF(to, at));
        };
        for (const auto &[a, b] : gaps) { piece(qMin(a, x + width)); from = qMax(from, b); }
        piece(x + width);
    };
    one(y);
    if (apart != 0) one(y + apart);
}
/// Where an outline crosses a stretch of heights: from its leftmost to its rightmost point in there.
static std::optional<std::pair<double, double>> crossing(const QPainterPath &path, double top, double bottom)
{
    if (const auto b = path.controlPointRect(); b.bottom() <= top || b.top() >= bottom) return std::nullopt;
    double least = 1e18, most = -1e18;
    for (const auto &polygon : path.toSubpathPolygons()) for (qsizetype i = 0; i + 1 < polygon.size(); ++i) {
        QPointF a = polygon[i], b = polygon[i + 1];
        if (a.y() > b.y()) std::swap(a, b);
        if (b.y() < top || a.y() > bottom) continue;
        const auto at = [&](double y) { return b.y() - a.y() < 1e-9 ? a.x() : a.x() + (b.x() - a.x()) * (y - a.y()) / (b.y() - a.y()); };
        for (const double v : {at(qMax(a.y(), top)), at(qMin(b.y(), bottom))}) { least = qMin(least, v); most = qMax(most, v); }
    }
    return most >= least ? std::optional(std::pair(least, most)) : std::nullopt;
}
void TextLayout::paint(QPainter *p, Pass pass, const TextFill *only) const
{
    if (!laid || text.isEmpty()) return;
    p->save();
    p->translate(area.x(), top);
    p->setRenderHint(QPainter::Antialiasing);
    const double k = laid->scale, pixels = std::sqrt(std::abs(p->deviceTransform().determinant()));
    const auto clip = p->hasClipping() ? p->clipBoundingRect() : QRectF();
    for (const auto &row : laid->rows) {
        if (!clip.isNull() && (row.y - row.height > clip.bottom() || row.y + row.height * 2 < clip.top())) continue;
        // Letters of one look in a row are one stretch.
        for (int i = 0; i < row.put.size();) {
            const Part &part = *row.put[i].own;
            const int number = part.clusters[row.put[i].cluster].run;
            int j = i;
            while (j < row.put.size() && part.clusters[row.put[j].cluster].run == number) ++j;
            const Run &run = part.runs[number];
            const auto &c = run.style.character;
            const int from = i;
            i = j;
            const bool isOther = c.fill && c.fill->kind == TextFill::Kind::Other, hasFill = c.fill && !isOther;
            if (pass == Pass::Stencil && !(hasFill && *c.fill == *only)) continue;
            const bool isWhite = pass == Pass::White || pass == Pass::Stencil, isHollow = pass == Pass::Rest && hasFill;
            const QColor letters = isWhite ? QColor(Qt::white) : isHollow ? QColor(Qt::transparent) : c.color.color();
            const double x = row.put[from].x, width = row.put[j - 1].x + row.put[j - 1].width - x, size = c.size * k;
            const double up = c.baseline * k + (c.superscript ? c.superscript * std::round(run.asked->font.ascent * size / 2) : 0), base = row.base - up;
            if (!isWhite && c.background) p->fillRect(QRectF(x, row.base - run.asked->font.ascent * size, width, (run.asked->font.ascent + run.asked->font.descent) * size), c.background->color());
            const auto &font = run.asked->font;
            QPainterPath all;
            all.setFillRule(Qt::WindingFill);
            // In steps, so that few outlines have to be kept.
            const double light = letters.isValid() ? qBound(0.0, 0.3 * letters.redF() + 0.59 * letters.greenF() + 0.11 * letters.blueF(), 1.0) : 1;
            const int more = isHollow || c.strokeWidth != 0 ? 0 : qRound(weightOf(size * pixels, light) / qMax(1.0, size * pixels) * 500) * 2;
            // Letter by letter is many times faster than one outline of all. Only where they shine through each other, or get an outline of their own, they have to be one.
            const bool isFilled = (isWhite || c.strokeWidth <= 0) && letters.alpha() > 0, isOne = letters.alpha() < 255 || (!isWhite && c.strokeWidth != 0);
            const auto add = [&](const QPainterPath &one) { if (isOne) all.addPath(one); else if (isFilled) p->fillPath(one, letters); };
            const double tall = size / 1000, wide = tall * (run.face == run.asked ? font.stretch : 1) * (c.expansion != 0 ? std::exp(c.expansion) : 1), slant = (run.face == run.asked ? font.slant : 0) + c.obliqueness;
            for (int n = from; n < j; ++n) {
                const auto &cluster = part.clusters[row.put[n].cluster];
                if (const auto h = row.put[n].hyphen) add(QTransform(wide, 0, -slant * tall, tall, row.put[n].x, base).map(run.face->outline(h, more)));
                for (int g = cluster.glyph; g < cluster.glyph + cluster.glyphs; ++g) {
                    const auto &glyph = part.glyphs[g];
                    const QTransform to(wide, 0, -slant * tall, tall, row.put[n].x + glyph.dx * wide, base + glyph.dy * tall);
                    if (run.face->isPicture) {
                        if (isHollow) continue;
                        const auto picture = run.face->picture(glyph.index);
                        p->save();
                        p->setTransform(to, true);
                        p->setRenderHint(QPainter::SmoothPixmapTransform);
                        if (isWhite) { auto shape = picture.image; QPainter q(&shape); q.setCompositionMode(QPainter::CompositionMode_SourceIn); q.fillRect(shape.rect(), Qt::white); q.end(); p->drawImage(picture.place, shape); }
                        else p->drawImage(picture.place, picture.image);
                        p->restore();
                    } else add(to.map(run.face->outline(glyph.index, more)));
                }
            }
            // The line below words leaves room for the letters that reach down through it.
            if (const int style = c.underline) {
                const int weight = style & 0xF;
                const double thick = std::ceil(font.underlineHeight * size * (weight == 2 ? 2 : weight == 9 ? 2.0 / 3 : 1) - 0.01), y = base + even(font.underlineHeight * size * 1.1 + thick / 2, thick), apart = weight == 9 ? thick * 2 : 0;
                QList<std::pair<double, double>> gaps;
                for (int n = from; n < j; ++n) {
                    const auto &cluster = part.clusters[row.put[n].cluster];
                    for (int g = cluster.glyph; g < cluster.glyph + cluster.glyphs; ++g) {
                        const QTransform to(wide, 0, -slant * tall, tall, row.put[n].x + part.glyphs[g].dx * wide, base + part.glyphs[g].dy * tall);
                        if (const auto cut = crossing(to.map(run.face->outline(part.glyphs[g].index)), y - thick / 2, y + apart + thick / 2)) { if (!gaps.isEmpty() && cut->first - thick <= gaps.last().second) gaps.last().second = qMax(gaps.last().second, cut->second + thick); else gaps.append({cut->first - thick, cut->second + thick}); }
                    }
                }
                drawLine(p, style, x, width, y, thick, apart, gaps, isWhite ? letters : c.underlineColor ? c.underlineColor->color() : letters);
            }
            if (!all.isEmpty()) {
                if (isFilled) p->fillPath(all, letters);
                if (!isWhite && c.strokeWidth != 0) {
                    QPen pen(c.strokeColor ? c.strokeColor->color() : c.color.color(), std::abs(c.strokeWidth) / 100 * size);
                    pen.setJoinStyle(Qt::SvgMiterJoin); pen.setCapStyle(Qt::FlatCap); pen.setMiterLimit(10);
                    p->strokePath(all, pen);
                }
            }
            if (const int style = c.strike) {
                const int weight = style & 0xF;
                const double thick = std::ceil(font.strikeHeight * size * (weight == 2 ? 2 : 1) - 0.01), middle = base - even(font.strike * size, thick);
                drawLine(p, style, x, width, weight == 9 ? middle - thick : middle, thick, weight == 9 ? thick * 2 : 0, {}, isWhite ? letters : c.strikeColor ? c.strikeColor->color() : letters);
            }
        }
    }
    p->restore();
}

// MARK: Typing in place
int TextLayout::positionAt(const QPointF &at) const
{
    if (!laid || laid->rows.isEmpty()) return 0;
    const double x = at.x() - area.x(), y = at.y() - top;
    int n = 0;
    while (n + 1 < laid->rows.size() && y >= laid->rows[n + 1].y) ++n;
    const auto &r = laid->rows[n];
    int best = r.from;
    double least = 1e18;
    const auto look = [&](int position, double place) { if (const double d = std::abs(place - x); d < least) { least = d; best = position; } };
    for (const auto &p : r.put) {
        const auto &c = p.own->clusters[p.cluster];
        if (c.isBreak) { look(c.from, p.x); continue; }
        // Letters that joined share their width.
        QTextBoundaryFinder f(QTextBoundaryFinder::Grapheme, QStringView(text.text).mid(c.from, c.length).toString());
        QList<int> stops{0};
        while (f.toNextBoundary() > 0) stops.append(int(f.position()));
        for (int i = 0; i < stops.size(); ++i) {
            const double part = double(i) / double(qMax(1, int(stops.size()) - 1));
            // The end of a line that goes on belongs to the next one.
            if (c.from + stops[i] >= r.from + r.length && n + 1 < laid->rows.size() && i) continue;
            look(c.from + stops[i], c.isBackwards ? p.x + p.width * (1 - part) : p.x + p.width * part);
        }
    }
    return qBound(0, best, text.length());
}
QRectF TextLayout::cursorAt(int position) const
{
    if (!laid || laid->rows.isEmpty()) return QRectF(area.center().x(), top, 0, 20);
    int n = 0;
    while (n + 1 < laid->rows.size() && position >= laid->rows[n + 1].from) ++n;
    const auto &r = laid->rows[n];
    double x = r.x;
    for (const auto &p : r.put) {
        const auto &c = p.own->clusters[p.cluster];
        if (position < c.from || position > c.from + c.length || (c.isBreak && position > c.from)) continue;
        const double part = c.isTab ? position - c.from : double(position - c.from) / qMax(1, c.length);
        x = c.isBackwards ? p.x + p.width * (1 - part) : p.x + p.width * part;
        if (position < c.from + c.length) break;
    }
    return QRectF(area.x() + x, top + r.y, 0, r.body);
}
QList<QRectF> TextLayout::selection(int from, int length) const
{
    QList<QRectF> out;
    if (!laid) return out;
    for (const auto &r : laid->rows) {
        QRectF now;
        for (const auto &p : r.put) {
            const auto &c = p.own->clusters[p.cluster];
            const int a = qMax(from, c.from), b = qMin(from + length, c.from + c.length);
            if (b <= a) { if (!now.isNull()) { out.append(now); now = {}; } continue; }
            const double k = p.width / qMax(1, c.length), x = c.isBackwards ? p.x + p.width - (b - c.from) * k : p.x + (a - c.from) * k;
            const QRectF one(area.x() + x, top + r.y, (b - a) * k, r.height);
            now = now.isNull() ? one : now.united(one);
        }
        if (!now.isNull()) out.append(now);
    }
    return out;
}

} // namespace amvon
