#include "RichText.h"
#include "Fontbook.h"
#include <QReadWriteLock>
#include <QRegularExpression>
#include <QTextBoundaryFinder>

namespace amvon {

// MARK: Editing
TextStyle RichText::styleAt(int position) const
{
    int at = 0;
    for (const auto &r : runs) { if (position < at + r.length) return r.style; at += r.length; }
    return runs.isEmpty() ? TextStyle() : runs.last().style;
}
static void tidy(QList<RichText::Run> &runs)
{
    QList<RichText::Run> out;
    for (auto &r : runs) { if (r.length <= 0) continue; if (!out.isEmpty() && out.last().style == r.style) out.last().length += r.length; else out.append(r); }
    runs = out;
}
/// Makes sure a run starts at `position` and returns its index.
static int cut(QList<RichText::Run> &runs, int position)
{
    int at = 0;
    for (int i = 0; i < runs.size(); ++i) {
        if (at == position) return i;
        if (position < at + runs[i].length) { auto rest = runs[i]; rest.length = at + runs[i].length - position; runs[i].length = position - at; runs.insert(i + 1, rest); return i + 1; }
        at += runs[i].length;
    }
    return int(runs.size());
}
RichText RichText::mid(int from, int length) const
{
    from = qBound(0, from, this->length());
    if (length < 0 || from + length > this->length()) length = this->length() - from;
    RichText t;
    t.text = text.mid(from, length);
    auto all = runs;
    const int a = cut(all, from), b = cut(all, from + length);
    t.runs = all.mid(a, b - a);
    return t;
}
void RichText::replace(int from, int length, const RichText &with)
{
    from = qBound(0, from, this->length()); length = qBound(0, length, this->length() - from);
    const int a = cut(runs, from), b = cut(runs, from + length);
    runs.remove(a, b - a);
    for (int i = 0; i < with.runs.size(); ++i) runs.insert(a + i, with.runs[i]);
    text.replace(from, length, with.text);
    tidy(runs);
}
void RichText::replace(int from, int length, const QString &with) { replace(from, length, RichText(with, styleAt(from > 0 ? from - 1 : 0))); }
void RichText::apply(int from, int length, const std::function<void(TextStyle &)> &change)
{
    from = qBound(0, from, this->length()); length = qBound(0, length, this->length() - from);
    const int a = cut(runs, from), b = cut(runs, from + length);
    for (int i = a; i < b; ++i) change(runs[i].style);
    tidy(runs);
}
void RichText::each(int from, int length, const std::function<void(int, int, const TextStyle &)> &f) const
{
    int at = 0;
    const int end = from + length;
    for (const auto &r : runs) { const int a = qMax(at, from), b = qMin(at + r.length, end); if (b > a) f(a, b - a, r.style); at += r.length; if (at >= end) break; }
}
QList<std::pair<int, int>> RichText::paragraphs() const
{
    QList<std::pair<int, int>> out;
    int start = 0;
    for (int i = 0; i < text.size(); ++i) if (text[i] == u'\n' || text[i] == QChar::ParagraphSeparator) { out.append({start, i + 1 - start}); start = i + 1; }
    if (start < text.size()) out.append({start, int(text.size()) - start});
    return out;
}
RichText RichText::scaled(double k) const
{
    if (k == 1) return *this;
    RichText t = *this;
    for (auto &r : t.runs) {
        auto &c = r.style.character;
        auto &p = r.style.paragraph;
        c.size *= k; c.kern *= k; c.baseline *= k;
        p.minLineHeight *= k; p.maxLineHeight *= k; p.lineSpacing *= k; p.spacing *= k; p.spacingBefore *= k; p.headIndent *= k; p.firstIndent *= k; p.tailIndent *= k; p.tabInterval *= k;
        if (p.list) for (auto &tab : p.tabs) tab.position *= k;
    }
    return t;
}
double RichText::biggest() const { double m = 0; for (const auto &r : runs) m = qMax(m, r.style.character.size); return qMax(m, 1.0); }

// MARK: Styles kept outside the RTF
QString RichText::plain(const ProElement &e) { return parse(e.rtf().value_or(QByteArray())).text; }
static std::optional<TextFill> readFill(const WireMessage &m, int gradient, int cutOut, int media, int other)
{
    TextFill f;
    if (const auto g = m.message(gradient)) { f.gradient = ProGradient::from(g->message(1).value_or(WireMessage())); f.acrossSlide = g->boolean(2); return f; }
    if (m.has(cutOut)) { f.kind = TextFill::Kind::CutOut; f.gradient = {}; return f; }
    if (const auto d = m.message(media); d && d->data(1)) { f.kind = TextFill::Kind::Media; f.data = *d->data(1); return f; }
    if (const auto d = m.data(other)) { f.kind = TextFill::Kind::Other; f.data = *d; return f; }
    return std::nullopt;
}
static void writeFill(const TextFill &f, WireMessage &m, int gradient, int cutOut, int media, int other)
{
    switch (f.kind) {
    case TextFill::Kind::Gradient: m.edit({gradient}, [&](WireMessage &o) { o.setMessage(1, f.gradient.raw(o.message(1))); o.setBool(2, f.acrossSlide); }); break;
    case TextFill::Kind::CutOut: m.setMessage(cutOut, WireMessage()); break;
    case TextFill::Kind::Media: m.edit({media}, [&](WireMessage &o) { o.setData(1, f.data); }); break;
    case TextFill::Kind::Other: m.setData(other, f.data); break;
    }
}
RichText RichText::styled(const ProElement &e)
{
    const RichText s = parse(e.rtf().value_or(QByteArray()));
    const auto a = e.raw.at({1, 13, 3});
    if (s.isEmpty() || !a) return s;
    const auto customs = a->messages(13);
    if (customs.isEmpty() && !a->has(2) && !a->has(14) && !a->has(16) && !a->has(17) && !a->has(18)) return s;
    const auto block = e.raw.at({1, 13});
    const QByteArray key = block ? block->encoded() : QByteArray();
    static QHash<QByteArray, RichText> cache;
    static QReadWriteLock lock;
    { QReadLocker l(&lock); if (const auto i = cache.constFind(key); i != cache.constEnd()) return *i; }
    RichText m = s;
    bool hasFill = false;
    for (const auto &c : customs) {
        const auto range = c.message(1).value_or(WireMessage());
        const int from = int(qBound(qint64(0), range.integer(1).value_or(0), qint64(m.length()))), to = int(qBound(qint64(from), range.integer(2).value_or(0), qint64(m.length())));
        const auto f = std::find_if(c.fields.begin(), c.fields.end(), [](const WireMessage::Field &x) { return x.number != 1; });
        if (to <= from || f == c.fields.end()) continue;
        switch (f->number) {
        case 2: if (const auto v = c.integer(2).value_or(0); v > 0 && v <= 4) m.apply(from, to - from, [&](TextStyle &x) { x.character.caps = ProElement::Capitalization(v); }); break;
        case 5: case 8: case 9: case 10: hasFill = true; if (const auto v = readFill(c, 5, 8, 9, 10)) m.apply(from, to - from, [&](TextStyle &x) { x.character.fill = v; }); break;
        default: { WireMessage one; one.fields.append(*f); const auto d = one.encoded(); m.apply(from, to - from, [&](TextStyle &x) { x.character.custom.insert(f->number, d); }); }
        }
    }
    // Capitals of the whole object count only for text typed into an empty box: ProPresenter ignores them once there are words.
    if (!hasFill) if (const auto v = wholeFill(e)) m.apply(0, m.length(), [&](TextStyle &x) { x.character.fill = v; });
    QWriteLocker l(&lock);
    if (cache.size() >= 4000) cache.clear();
    cache.insert(key, m);
    return m;
}
std::optional<TextFill> RichText::wholeFill(const ProElement &e) { const auto a = e.raw.at({1, 13, 3}); return a ? readFill(*a, 14, 16, 17, 18) : std::nullopt; }
static int readLine(const std::optional<WireMessage> &m)
{
    if (!m || m->integer(1).value_or(0) <= 0) return 0;
    const auto style = *m->integer(1);
    return (style == 2 ? 2 : style == 3 ? 9 : 1) | int(m->integer(2).value_or(0) & 7) << 8 | (m->boolean(3) ? 0x8000 : 0);
}
static void writeLine(int v, WireMessage &m)
{
    const int weight = v & 0xF;
    setNonZeroInt(m, 1, weight == 0 ? 0 : weight == 9 ? 3 : weight == 2 ? 2 : 1); setNonZeroInt(m, 2, weight == 0 ? 0 : v >> 8 & 7); m.setBool(3, v & 0x8000);
}
TextStyle RichText::baseStyle(const ProElement &e)
{
    if (const auto t = styled(e); !t.isEmpty()) return t.styleAt(0);
    TextStyle s;
    s.paragraph.alignment = ProElement::Alignment::Center;
    const auto a = e.raw.at({1, 13, 3});
    if (!a) return s;
    auto &c = s.character;
    auto &p = s.paragraph;
    c.font = fontbook::postScriptName(e.fontName().value_or(c.font)); c.size = e.fontSize().value_or(80); c.color = e.textColor().value_or(ProColor::white());
    p.alignment = e.alignment().value_or(ProElement::Alignment::Left);
    if (const auto m = a->message(6)) {
        const auto v = [&](int n) { return m->real(n).value_or(0); };
        p.firstIndent = v(2); p.headIndent = v(3); p.tailIndent = v(4); p.lineHeightMultiple = v(5); p.maxLineHeight = v(6); p.minLineHeight = v(7); p.lineSpacing = v(8); p.spacing = v(9); p.spacingBefore = v(10);
    }
    c.kern = a->real(7).value_or(0);
    c.underline = readLine(a->message(4)); c.strike = readLine(a->message(9));
    if (const double w = a->real(11).value_or(0); w != 0) { c.strokeWidth = w; const auto k = a->message(12); c.strokeColor = k ? ProColor(*k) : ProColor::black(); }
    c.caps = e.capitalization(); c.fill = wholeFill(e);
    return s;
}
static void writeParagraph(const ParagraphStyle &p, WireMessage &m)
{
    m.setInt(1, p.alignment == ProElement::Alignment::Left ? std::nullopt : std::optional<qint64>(int(p.alignment)));
    setNonZero(m, 2, p.firstIndent); setNonZero(m, 3, p.headIndent); setNonZero(m, 4, p.tailIndent); m.setReal(5, p.lineHeightMultiple == 0 ? 1 : p.lineHeightMultiple);
    setNonZero(m, 6, p.maxLineHeight); if (p.minLineHeight != 0 || m.has(7)) setNonZero(m, 7, p.minLineHeight);
    setNonZero(m, 8, p.lineSpacing); setNonZero(m, 9, p.spacing); setNonZero(m, 10, p.spacingBefore);
    m.edit({13}, [&](WireMessage &l) {
        if (!p.list) { l = WireMessage(); return; }
        int kind = 4;
        QString before, after;
        for (const auto &[name, number] : RichText::listFormats()) if (const auto at = p.list->format.indexOf(name); at >= 0) { kind = number; before = p.list->format.left(at); after = p.list->format.mid(at + name.size()); break; }
        l.setBool(1, true); setNonZeroInt(l, 2, kind); l.setString(3, before.isEmpty() ? std::nullopt : std::optional(before)); l.setString(4, after.isEmpty() ? std::nullopt : std::optional(after)); l.setInt(5, qMax(1, p.list->start));
    });
    m.setMessages(14, p.list ? QList<WireMessage>{m.message(13).value_or(WireMessage())} : QList<WireMessage>());
}
static QList<WireMessage> writeCustoms(const RichText &t)
{
    QList<WireMessage> out;
    // Neighbours with the same value make one range, whatever else differs between them.
    const auto ranges = [&](auto value, auto write) {
        using V = decltype(value(CharStyle()));
        V now{};
        int from = 0;
        const auto end = [&](int to) {
            if (now == V{} || to <= from) return;
            WireMessage m, range;
            setNonZeroInt(range, 1, from); setNonZeroInt(range, 2, to); m.setMessage(1, range); write(m, now); out.append(m);
        };
        t.each(0, t.length(), [&](int at, int, const TextStyle &s) { const V v = value(s.character); if (v == now) return; end(at); now = v; from = at; });
        end(t.length());
    };
    ranges([](const CharStyle &c) { return int(c.caps); }, [](WireMessage &m, int v) { m.setInt(2, v); });
    ranges([](const CharStyle &c) { return c.fill; }, [](WireMessage &m, const std::optional<TextFill> &v) { writeFill(*v, m, 5, 8, 9, 10); });
    for (const int n : {3, 4, 6, 7, 11, 12, 13, 14}) ranges([n](const CharStyle &c) { return c.custom.value(n); }, [](WireMessage &m, const QByteArray &v) { if (const auto one = WireMessage::parse(v)) m.fields += one->fields; });
    return out;
}
void RichText::store(ProElement &e, const std::optional<TextStyle> &emptyStyle) const
{
    e.setRtf(rtf());
    if (isEmpty() && !emptyStyle) { e.raw.edit({1, 13, 3}, [](WireMessage &m) { m.remove(13); }); return; }
    const TextStyle s = isEmpty() ? *emptyStyle : styleAt(0);
    const auto &c = s.character;
    e.raw.edit({1, 13, 3}, [&](WireMessage &m) {
        m.edit({1}, [&](WireMessage &o) {
            if (o.string(1) != c.font) { const QString face = fontbook::styleOf(c.font); o.setString(1, c.font); o.setString(9, face.isEmpty() ? c.font : fontbook::familyOf(c.font)); o.setString(10, face.isEmpty() ? std::nullopt : std::optional(face)); }
            o.setReal(2, c.size); o.setBool(4, fontbook::isItalic(c.font)); o.setBool(8, fontbook::isBold(c.font));
        });
        setNonZeroInt(m, 2, int(c.caps));
        for (const int n : {3, 16, 17, 18}) m.remove(n);
        if (!c.fill || c.fill->kind != TextFill::Kind::Gradient) m.remove(14);
        if (c.fill) writeFill(*c.fill, m, 14, 16, 17, 18); else m.setMessage(3, c.color.raw());
        m.edit({4}, [&](WireMessage &o) { writeLine(c.underline, o); }); m.edit({9}, [&](WireMessage &o) { writeLine(c.strike, o); });
        const auto color = [&](int n, const std::optional<ProColor> &v) { m.setMessage(n, v ? std::optional(v->raw()) : std::nullopt); };
        color(5, c.underlineColor); color(10, c.strikeColor);
        m.edit({6}, [&](WireMessage &o) { writeParagraph(s.paragraph, o); });
        setNonZero(m, 7, c.kern); setNonZeroInt(m, 8, c.superscript);
        setNonZero(m, 11, c.strokeWidth);
        if (c.strokeColor) m.setMessage(12, c.strokeColor->raw());
        color(15, c.background);
        m.setMessages(13, writeCustoms(*this));
    });
}
const QList<std::pair<QString, int>> &RichText::listFormats()
{
    static const QList<std::pair<QString, int>> l{{QStringLiteral("{box}"), 0}, {QStringLiteral("{check}"), 1}, {QStringLiteral("{circle}"), 2}, {QStringLiteral("{diamond}"), 3}, {QStringLiteral("{disc}"), 4}, {QStringLiteral("{hyphen}"), 5}, {QStringLiteral("{square}"), 6},
        {QStringLiteral("{decimal}"), 7}, {QStringLiteral("{lower-alpha}"), 8}, {QStringLiteral("{upper-alpha}"), 9}, {QStringLiteral("{lower-roman}"), 10}, {QStringLiteral("{upper-roman}"), 11}};
    return l;
}

// MARK: Lists
static QString roman(int n)
{
    if (n < 1) return QString::number(n);
    static const std::pair<int, const char *> parts[] = {{1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"}, {100, "C"}, {90, "XC"}, {50, "L"}, {40, "XL"}, {10, "X"}, {9, "IX"}, {5, "V"}, {4, "IV"}, {1, "I"}};
    QString o;
    n %= 4000;
    for (const auto &[value, letters] : parts) for (; n >= value; n -= value) o += QLatin1String(letters);
    return o;
}
QString RichText::marker(const ListStyle &l, int number)
{
    const auto from = l.format.indexOf(u'{'), to = l.format.indexOf(u'}', from);
    if (from < 0 || to < 0) return l.format;
    const QString kind = l.format.mid(from + 1, to - from - 1);
    static const QHash<QString, char16_t> signs{{QStringLiteral("box"), 0x25AB}, {QStringLiteral("check"), 0x2713}, {QStringLiteral("circle"), 0x25E6}, {QStringLiteral("diamond"), 0x25C6}, {QStringLiteral("disc"), 0x2022}, {QStringLiteral("hyphen"), 0x2043}, {QStringLiteral("square"), 0x25AA}};
    QString m;
    if (const auto s = signs.constFind(kind); s != signs.constEnd()) m = QString(QChar(*s));
    else if (kind == u"lower-alpha" || kind == u"lower-latin") m = QString(QChar(u'a' + (qMax(1, number) - 1) % 26));
    else if (kind == u"upper-alpha" || kind == u"upper-latin") m = QString(QChar(u'A' + (qMax(1, number) - 1) % 26));
    else if (kind == u"lower-roman") m = roman(number).toLower(); else if (kind == u"upper-roman") m = roman(number);
    else if (kind == u"lower-hexadecimal") m = QString::number(number, 16); else if (kind == u"upper-hexadecimal") m = QString::number(number, 16).toUpper(); else if (kind == u"octal") m = QString::number(number, 8);
    else if (kind == u"decimal-leading-zero") m = QStringLiteral("%1").arg(number, 2, 10, QLatin1Char('0'));
    else if (kind == u"lower-greek" || kind == u"upper-greek") { const int n = (qMax(1, number) - 1) % 24; m = QString(QChar((kind[0] == u'l' ? 0x3B1 : 0x391) + n + (n > 16 ? 1 : 0))); }
    else m = QString::number(number);
    return l.format.left(from) + m + l.format.mid(to + 1);
}
static RichText withMarkers(const RichText &t)
{
    if (std::none_of(t.runs.begin(), t.runs.end(), [](const RichText::Run &r) { return r.style.paragraph.list.has_value(); })) return t;
    RichText m = t;
    int number = 0, added = 0;
    for (const auto &[from, length] : t.paragraphs()) {
        const TextStyle s = t.styleAt(from);
        if (!s.paragraph.list) { number = 0; continue; }
        const QString mark = u'\t' + RichText::marker(*s.paragraph.list, qMax(1, s.paragraph.list->start) + number) + u'\t';
        m.replace(from + added, 0, RichText(mark, s));
        added += int(mark.size()); ++number;
    }
    return m;
}

// MARK: Display
/// Like the Mac: what replaces letters looks like the first of them, what is only inserted like the letter in front.
static RichText replacing(const RichText &t, const QString &pattern, const QString &with)
{
    const QRegularExpression re(pattern, QRegularExpression::UseUnicodePropertiesOption);
    RichText out;
    int at = 0;
    for (auto i = re.globalMatch(t.text); i.hasNext();) {
        const auto m = i.next();
        const int from = int(m.capturedStart()), length = int(m.capturedLength());
        out.append(t.mid(at, from - at));
        out.append(RichText(with, t.styleAt(length ? from : qMax(0, from - 1))));
        at = from + length;
    }
    if (at == 0 && out.isEmpty()) return t;
    out.append(t.mid(at));
    return out;
}
static QString firstUpper(const QString &letter)
{
    // A few letters have a third shape for the start of a word: ǆ, ǅ, Ǆ.
    if (const auto title = letter[0].toTitleCase(); letter.size() == 1 && title != letter[0].toUpper()) return title;
    const QString up = letter.toUpper();
    return up.size() > letter.size() ? up.left(1) + up.mid(1).toLower() : up;
}
static RichText capitalized(const RichText &t, ProElement::Capitalization c)
{
    using C = ProElement::Capitalization;
    RichText out;
    switch (c) {
    case C::None: return t;
    case C::AllCaps: t.each(0, t.length(), [&](int at, int n, const TextStyle &s) { out.append(RichText(t.text.mid(at, n).toUpper(), s)); }); return out;
    case C::SmallCaps:
        t.each(0, t.length(), [&](int at, int n, const TextStyle &s) {
            const QString part = t.text.mid(at, n);
            TextStyle small = s;
            small.character.size *= 0.78;
            QTextBoundaryFinder f(QTextBoundaryFinder::Grapheme, part);
            for (qsizetype from = 0, to; from < part.size(); from = to) { to = f.toNextBoundary(); if (to < 0) to = part.size(); const QString one = part.mid(from, to - from), up = one.toUpper(); out.append(RichText(up, up == one ? s : small)); }
        });
        return out;
    case C::Title: case C::Start: {
        static const QSet<QString> minor = [] { const QString l = QStringLiteral("a an and as at but by for in nor of on or the to up и а но в во на с со к о об от по за из у և ու"); const auto w = l.split(u' '); return QSet<QString>(w.begin(), w.end()); }();
        QList<int> starts;
        QTextBoundaryFinder f(QTextBoundaryFinder::Word, t.text);
        for (qsizetype from = 0; from >= 0 && from < t.text.size();) {
            const bool isWord = f.boundaryReasons() & QTextBoundaryFinder::StartOfItem;
            const auto to = f.toNextBoundary();
            const auto end = to < 0 ? t.text.size() : to;
            if (isWord && (c == C::Start || starts.isEmpty() || !minor.contains(t.text.mid(from, end - from).toLower()))) starts.append(int(from));
            if (to < 0) break;
            from = to;
        }
        out = t;
        QTextBoundaryFinder letters(QTextBoundaryFinder::Grapheme, t.text);
        for (auto i = starts.crbegin(); i != starts.crend(); ++i) {
            letters.setPosition(*i);
            const auto to = letters.toNextBoundary();
            const int n = int(to < 0 ? t.text.size() : to) - *i;
            out.replace(*i, n, RichText(firstUpper(t.text.mid(*i, n)), t.styleAt(*i)));
        }
        return out;
    }
    }
    return t;
}
static RichText capitalized(const RichText &t)
{
    if (std::all_of(t.runs.begin(), t.runs.end(), [](const RichText::Run &r) { return r.style.character.caps == ProElement::Capitalization::None; })) return t;
    RichText out;
    // Neighbours with the same capitals belong together: a word may have two colours.
    int from = 0;
    auto now = t.runs.first().style.character.caps;
    const auto end = [&](int to) { out.append(capitalized(t.mid(from, to - from), now)); from = to; };
    t.each(0, t.length(), [&](int at, int, const TextStyle &s) { if (s.character.caps != now) { end(at); now = s.character.caps; } });
    end(t.length());
    return out;
}
RichText RichText::display(const ProElement &e, const RichText *override)
{
    RichText s;
    if (override) {
        s = *override;
        const auto caps = e.capitalization();
        const auto fill = wholeFill(e);
        if (caps != ProElement::Capitalization::None || fill) s.apply(0, s.length(), [&](TextStyle &x) { if (caps != ProElement::Capitalization::None) x.character.caps = caps; if (fill) x.character.fill = fill; });
    } else s = styled(e);
    s = capitalized(s);
    static const QString breaks = QStringLiteral("[\\r\\n\\x{2028}\\x{2029}]+"), spaces = QStringLiteral("\\s+");
    switch (e.lineTransform()) {
    case ProElement::LineTransform::None: break;
    case ProElement::LineTransform::SingleLine: s = replacing(s, breaks, QStringLiteral(" ")); break;
    case ProElement::LineTransform::ReplaceReturns: s = replacing(s, breaks, lineDelimiter(e)); break;
    case ProElement::LineTransform::WordPerLine: s = replacing(s, spaces, QStringLiteral("\n")); break;
    case ProElement::LineTransform::CharacterPerLine: s = replacing(replacing(s, spaces, QString()), QStringLiteral("(?<=.)(?=.)"), QStringLiteral("\n")); break;
    }
    return withMarkers(s);
}

} // namespace amvon
