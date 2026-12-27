#include "Typing.h"
#include "SlideEditor.h"
#include <QMimeData>
#include <QTextBoundaryFinder>

namespace amvon::editor {

// MARK: Layout
ProElement TypingLayout::open(const ProElement &e)
{
    ProElement o = e;
    if (o.lineTransform() != ProElement::LineTransform::None) o.setLineTransform(ProElement::LineTransform::None);
    // Capitals and fills are in the letters by now. Those of the whole object count for replaced words only.
    auto a = o.raw.at({1, 13, 3});
    if (a) for (const int n : {2, 14, 16, 17, 18}) if (a->has(n)) { a->remove(n); o.raw.edit({1, 13, 3}, [&](WireMessage &m) { m = *a; }); }
    return o;
}
/// Capitals letter for letter: the caret has to find its place, so nothing gets longer here.
static void capitalize(RichText &t, int from, int to, ProElement::Capitalization c)
{
    using C = ProElement::Capitalization;
    if (c == C::AllCaps || c == C::SmallCaps) {
        for (int i = from; i < to; ++i) if (const QChar up = t.text[i].toUpper(); up != t.text[i]) {
            t.text[i] = up;
            if (c == C::SmallCaps) t.apply(i, 1, [](TextStyle &x) { x.character.size *= 0.78; });
        }
        return;
    }
    static const QSet<QString> minor = [] { const auto w = QStringLiteral("a an and as at but by for in nor of on or the to up и а но в во на с со к о об от по за из у և ու").split(u' '); return QSet<QString>(w.begin(), w.end()); }();
    const QString part = t.text.mid(from, to - from);
    QTextBoundaryFinder f(QTextBoundaryFinder::Word, part);
    bool isFirst = true;
    for (qsizetype i = 0; i < part.size();) {
        const bool isWord = f.boundaryReasons() & QTextBoundaryFinder::StartOfItem;
        const auto next = f.toNextBoundary(), end = next < 0 ? part.size() : next;
        if (isWord) { if (c == C::Start || isFirst || !minor.contains(part.mid(i, end - i).toLower())) t.text[from + i] = part[i].toTitleCase(); isFirst = false; }
        if (next < 0) break;
        i = next;
    }
}
RichText TypingLayout::prepared(const RichText &t)
{
    using C = ProElement::Capitalization;
    RichText out = t;
    // Neighbours with the same capitals belong together: a word may have two colours.
    int from = 0;
    C now = C::None;
    const auto end = [&](int to) { if (now != C::None && to > from) capitalize(out, from, to, now); from = to; };
    t.each(0, t.length(), [&](int at, int, const TextStyle &s) { if (s.character.caps != now) { end(at); now = s.character.caps; } });
    end(t.length());
    out.apply(0, out.length(), [](TextStyle &s) {
        s.character.caps = C::None;
        // Gradients and cut-outs cannot be typed in, so the words show in a plain colour that can be read.
        if (s.character.fill) { const auto &f = *s.character.fill; s.character.color = f.kind == TextFill::Kind::Gradient && !f.gradient.stops.isEmpty() ? f.gradient.stops.first().color : ProColor::white(); s.character.fill = std::nullopt; }
        // Markers of lists are drawn beside the words, not typed.
        if (s.paragraph.list) { s.paragraph.list = std::nullopt; s.paragraph.firstIndent = s.paragraph.headIndent; }
    });
    return out;
}
static TextLayout laidOut(const ProElement &e, const RichText &t, const TextStyle &next)
{
    ProElement o = TypingLayout::open(e);
    // An empty box has a line for the caret all the same.
    const RichText words = t.isEmpty() ? RichText(QString(QChar(0x200B)), next) : t;
    const auto mode = o.textScaling();
    const bool fits = mode != ProElement::Scaling::None && mode != ProElement::Scaling::Container;
    const double k = fits ? TextLayout(o, &words).scale : 1;
    const RichText p = TypingLayout::prepared(words).scaled(k);
    if (fits) o.setTextScaling(ProElement::Scaling::None);
    TextLayout l(o, &p);
    l.scale = k;
    return l;
}
TypingLayout::TypingLayout(const ProElement &e, const RichText &t, const TextStyle &next) : layout(laidOut(e, t, next)) {}

// MARK: Session
static constexpr auto rtfMime = "text/rtf";
static constexpr auto rtfWindows = "application/x-qt-windows-mime;value=\"Rich Text Format\"";
enum { NoRun, Letters, Backwards, Forwards };

TypingSession::TypingSession(SlideEditor *editor, const ProElement &e, bool all) : QObject(editor), id(e.id()), editor(editor), words(RichText::styled(e))
{
    typed = words.isEmpty() ? RichText::baseStyle(e) : words.styleAt(words.length() - 1);
    fixed = all ? 0 : words.length();
    cursor = words.length();
    saved.append({words, 0});
    pause.setSingleShot(true);
    pause.setInterval(1500);
    connect(&pause, &QTimer::timeout, this, &TypingSession::save);
}
ProElement TypingSession::element() const { const auto *e = editor->element(id); return e ? *e : ProElement(); }
RichText TypingSession::shown() const
{
    if (preedit.isEmpty()) return words;
    RichText t = words;
    TextStyle s = typed;
    s.character.underline = 1;
    t.replace(cursor, 0, RichText(preedit, s));
    return t;
}
const TypingLayout &TypingSession::layout() const
{
    const auto e = element();
    if (!placed || !(placedFor == e)) { placed.emplace(e, shown(), typed); placedFor = e; }
    return *placed;
}
void TypingSession::touched()
{
    placed.reset();
    if (!isOver) pause.start();
    emit changed();
}
void TypingSession::lookHere()
{
    if (words.isEmpty()) return;
    const bool atStart = cursor == 0 || words.text[cursor - 1] == u'\n';
    typed = words.styleAt(atStart && cursor < words.length() ? cursor : qMax(0, cursor - 1));
    typed.character.custom.clear();
}
void TypingSession::select(int a, int c)
{
    a = qBound(0, a, length()); c = qBound(0, c, length());
    if (a == fixed && c == cursor) return;
    fixed = a; cursor = c; run = NoRun; column.reset();
    lookHere();
    emit moved();
}

// MARK: Typing
void TypingSession::remember(int kind)
{
    if (kind != NoRun && kind == run && !undone.isEmpty()) { redone.clear(); return; }
    undone.append({words, cursor, fixed, typed});
    if (undone.size() > 500) undone.removeFirst();
    redone.clear();
    run = kind;
}
void TypingSession::put(int from, int n, const RichText &t)
{
    words.replace(from, n, t);
    cursor = fixed = from + t.length();
    column.reset();
    // One paragraph has one look: joined to another, it takes that of its beginning.
    const auto [a, len] = paragraphAt(from);
    if (len > 0) {
        const auto p = words.styleAt(a).paragraph;
        bool mixed = false;
        words.each(a, len, [&](int, int, const TextStyle &s) { mixed |= !(s.paragraph == p); });
        if (mixed) words.apply(a, len, [&](TextStyle &s) { s.paragraph = p; });
    }
    touched();
}
static QString clean(QString t)
{
    t.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    for (auto &c : t) if (c == u'\r' || c == u'\v' || c == u'\f' || c == QChar::LineSeparator || c == QChar::ParagraphSeparator) c = u'\n';
    t.removeIf([](QChar c) { return (c.unicode() < 32 && c != u'\n' && c != u'\t') || c == QChar(0x7F) || c == QChar::Null || c == QChar(0xFFFC); });
    return t;
}
void TypingSession::insert(const QString &given)
{
    const QString t = clean(given);
    if (t.isEmpty() && !hasSelection()) return;
    preedit.clear(); preeditCaret = 0;
    const bool alone = t.size() <= 2 && !hasSelection() && t != u"\n";
    remember(alone ? Letters : NoRun);
    const auto look = typed;
    put(selectionStart(), selectionLength(), RichText(t, look));
    typed = look;
}
void TypingSession::insert(const RichText &given)
{
    RichText t = given;
    for (int i = t.length() - 1; i >= 0; --i) { const QString one = clean(t.text.mid(i, 1)); if (one != t.text.mid(i, 1)) t.replace(i, 1, RichText(one, t.styleAt(i))); }
    if (t.isEmpty()) return;
    preedit.clear(); preeditCaret = 0;
    remember(NoRun);
    put(selectionStart(), selectionLength(), t);
    lookHere();
}
void TypingSession::compose(const QString &t, int caretInside)
{
    if (t == preedit && caretInside == preeditCaret) return;
    if (!t.isEmpty() && hasSelection()) insert(QString());
    preedit = t;
    preeditCaret = qBound(0, caretInside, int(t.size()));
    placed.reset();
    emit changed();
}

// MARK: Moving
static int kindOf(QChar c) { return c == u'\n' ? 0 : c.isSpace() ? 1 : c.isLetterOrNumber() || c.isMark() || c.isSurrogate() || c == u'_' || c == u'\'' || c == u'’' ? 2 : 3; }
int TypingSession::wordStart(int at) const
{
    const QString &t = words.text;
    if (at > 0 && t[at - 1] == u'\n') return at - 1;
    while (at > 0 && kindOf(t[at - 1]) == 1) --at;
    if (at == 0 || t[at - 1] == u'\n') return at;
    const int k = kindOf(t[at - 1]);
    while (at > 0 && kindOf(t[at - 1]) == k) --at;
    return at;
}
int TypingSession::wordEnd(int at) const
{
    const QString &t = words.text;
    if (at < t.size() && t[at] == u'\n') return at + 1;
    if (at < t.size() && kindOf(t[at]) != 1) { const int k = kindOf(t[at]); while (at < t.size() && kindOf(t[at]) == k) ++at; }
    while (at < t.size() && kindOf(t[at]) == 1) ++at;
    return at;
}
std::pair<int, int> TypingSession::wordAt(int at) const
{
    const QString &t = words.text;
    if (t.isEmpty()) return {0, 0};
    if (at >= t.size() || (kindOf(t[at]) != 2 && at > 0 && kindOf(t[at - 1]) == 2)) --at;
    at = qMax(0, at);
    const int k = kindOf(t[at]);
    if (k == 0) return {at, 0};
    int a = at, b = at;
    while (a > 0 && kindOf(t[a - 1]) == k) --a;
    while (b < t.size() && kindOf(t[b]) == k) ++b;
    return {a, b - a};
}
std::pair<int, int> TypingSession::paragraphAt(int at) const
{
    const QString &t = words.text;
    const auto a = at > 0 ? t.lastIndexOf(u'\n', at - 1) + 1 : 0, b = t.indexOf(u'\n', at);
    return {int(a), int((b < 0 ? t.size() : b + 1) - a)};
}
static int letter(const QString &t, int at, bool forward)
{
    QTextBoundaryFinder f(QTextBoundaryFinder::Grapheme, t);
    f.setPosition(at);
    const auto p = forward ? f.toNextBoundary() : f.toPreviousBoundary();
    return p < 0 ? (forward ? int(t.size()) : 0) : int(p);
}
/// Where the line of the caret begins and ends. At the end of a wrapped line the caret stands before its last space, or it would show on the next one.
static std::pair<int, int> lineAt(const QList<TextLayout::Line> &lines, const QString &t, int at)
{
    qsizetype i = 0;
    while (i + 1 < lines.size() && lines[i + 1].from <= at) ++i;
    if (lines.isEmpty()) return {0, 0};
    const int from = lines[i].from;
    int end = qMin(int(t.size()), from + lines[i].length);
    if (end > from && t[end - 1] == u'\n') --end;
    else if (i + 1 < lines.size() && lines[i + 1].from == end && end > from) end = letter(t, end, false);
    return {from, end};
}
void TypingSession::move(Step by, bool forward, bool keep)
{
    int at = cursor;
    if (!keep && hasSelection() && by == Step::Letter) at = forward ? selectionStart() + selectionLength() : selectionStart();
    else switch (by) {
        case Step::Letter: at = letter(words.text, cursor, forward); break;
        case Step::Word: at = forward ? wordEnd(cursor) : wordStart(cursor); break;
        case Step::Line: { const auto l = lineAt(layout().layout.lines(), words.text, cursor); at = words.isEmpty() ? 0 : forward ? l.second : l.first; break; }
        case Step::Paragraph: { const auto p = paragraphAt(cursor); at = forward ? p.first + p.second : cursor > p.first ? p.first : paragraphAt(qMax(0, cursor - 1)).first; break; }
        case Step::All: at = forward ? length() : 0; break;
    }
    select(keep ? fixed : at, at);
}
void TypingSession::moveSideways(bool right, bool keep)
{
    const auto p = paragraphAt(cursor);
    const bool backwards = words.text.mid(p.first, p.second).isRightToLeft();
    const auto &l = layout().layout;
    if (!keep && hasSelection()) {
        const int a = selectionStart(), b = a + selectionLength();
        const auto x = l.cursorAt(a), y = l.cursorAt(b);
        const int left = qAbs(x.y() - y.y()) < 1 ? (x.x() <= y.x() ? a : b) : (backwards ? b : a);
        const int at = right ? (left == a ? b : a) : left;
        select(at, at);
        return;
    }
    const auto here = l.cursorAt(cursor);
    const int next = letter(words.text, cursor, true), before = letter(words.text, cursor, false);
    const auto side = [&](int at) { const auto c = l.cursorAt(at); return at != cursor && qAbs(c.y() - here.y()) < 1 ? c.x() - here.x() : 0.0; };
    const double n = side(next), b = side(before);
    int at;
    if (n != 0 && (n > 0) == right) at = next;
    else if (b != 0 && (b > 0) == right) at = before;
    else at = right != backwards ? next : before;
    select(keep ? fixed : at, at);
}
void TypingSession::moveLine(int by, bool keep)
{
    const auto &l = layout().layout;
    const auto lines = l.lines();
    if (lines.isEmpty() || words.isEmpty()) return;
    qsizetype i = 0;
    while (i + 1 < lines.size() && lines[i + 1].from <= cursor) ++i;
    const double x = column.value_or(l.cursorAt(cursor).x());
    const auto to = i + by;
    const int at = to < 0 ? 0 : to >= lines.size() ? length() : qBound(0, l.positionAt({x, lines[to].rect.center().y()}), length());
    select(keep ? fixed : at, at);
    column = x;
}
void TypingSession::erase(Step by, bool forward)
{
    int a = selectionStart(), n = selectionLength();
    const bool one = !n && by == Step::Letter;
    if (!n) {
        int to = cursor;
        if (by == Step::Word) to = forward ? wordEnd(cursor) : wordStart(cursor);
        else if (forward) to = letter(words.text, cursor, true);
        // One press takes one sign away: of a letter with marks only the last mark, of an emoji all of it.
        else if (cursor > 0) { const QChar c = words.text[cursor - 1]; to = c.isMark() && !c.isSurrogate() && c != QChar(0xFE0F) && c != QChar(0x20E3) ? cursor - 1 : letter(words.text, cursor, false); }
        a = qMin(cursor, to); n = qAbs(cursor - to);
    }
    if (!n) return;
    remember(one ? (forward ? Forwards : Backwards) : NoRun);
    const auto look = words.styleAt(a);
    put(a, n, RichText());
    if (words.isEmpty()) typed = look; else lookHere();
}

// MARK: Clipboard
QMimeData *TypingSession::copied() const
{
    if (!hasSelection()) return nullptr;
    auto *m = new QMimeData;
    const auto t = words.mid(selectionStart(), selectionLength());
    m->setText(t.text);
    const auto rtf = t.rtf();
#ifdef Q_OS_WIN
    m->setData(QString::fromLatin1(rtfWindows), rtf);
#endif
    m->setData(QString::fromLatin1(rtfMime), rtf);
    return m;
}
static QByteArray rtfIn(const QMimeData *m)
{
    for (const auto *f : {rtfWindows, rtfMime, "application/rtf"}) if (const auto d = m->data(QString::fromLatin1(f)); d.startsWith("{\\rtf")) return d;
    return {};
}
bool TypingSession::canPaste(const QMimeData *m) { return m && (m->hasText() || !rtfIn(m).isEmpty()); }
bool TypingSession::paste(const QMimeData *m, bool styled)
{
    if (!canPaste(m)) return false;
    const auto rtf = rtfIn(m);
    if (styled && !rtf.isEmpty()) if (const auto t = RichText::parse(rtf); !t.isEmpty()) { insert(t); return true; }
    const QString t = m->hasText() ? m->text() : RichText::parse(rtf).text;
    if (t.isEmpty()) return false;
    remember(NoRun);
    const bool was = canUndo();
    insert(t);
    // One step back takes all of it away.
    if (was && undone.size() > 1 && undone[undone.size() - 2].words == undone.last().words) undone.removeLast();
    run = NoRun;
    return true;
}

// MARK: Style
QList<TextStyle> TypingSession::styles() const
{
    if (words.isEmpty()) return {typed};
    QList<TextStyle> out;
    words.each(hasSelection() ? selectionStart() : 0, hasSelection() ? selectionLength() : length(), [&](int, int, const TextStyle &s) { out.append(s); });
    return out;
}
void TypingSession::style(bool paragraphs, const Styling &change)
{
    int from = hasSelection() ? selectionStart() : 0, n = hasSelection() ? selectionLength() : length();
    if (paragraphs && hasSelection()) { const int a = paragraphAt(from).first; const auto z = paragraphAt(qMax(from, from + n - 1)); n = z.first + z.second - a; from = a; }
    RichText next = words;
    next.apply(from, n, change);
    TextStyle look = typed;
    change(look);
    if (next == words && look == typed) return;
    remember(NoRun);
    words = next; typed = look;
    touched();
}

// MARK: History
void TypingSession::undo()
{
    if (undone.isEmpty()) return;
    redone.append({words, cursor, fixed, typed});
    const auto s = undone.takeLast();
    words = s.words; cursor = s.cursor; fixed = s.fixed; typed = s.typed; run = NoRun; column.reset();
    touched();
}
void TypingSession::redo()
{
    if (redone.isEmpty()) return;
    undone.append({words, cursor, fixed, typed});
    const auto s = redone.takeLast();
    words = s.words; cursor = s.cursor; fixed = s.fixed; typed = s.typed; run = NoRun; column.reset();
    touched();
}

// MARK: Saving
void TypingSession::save()
{
    pause.stop();
    run = NoRun;
    if (isOver || isSaving || words == saved.last().words) return;
    isSaving = true;
    auto *host = editor->host;
    // Back at what was there before the last save: that step goes, instead of another one on top of it.
    if (saved.size() > 1 && words == saved[saved.size() - 2].words && saved.last().news == news && host->canUndo() && host->undoName() == u"Edit text") { saved.removeLast(); saved.last().news = news; host->undo(); }
    else {
        saved.append({words, news});
        editor->apply(QStringLiteral("Edit text"), [&](ProSlide &s) {
            editElement(s, id, [&](ProElement &e) { words.store(e, typed); if (const auto k = e.raw.integer(4).value_or(0); !(k & 2)) e.raw.setInt(4, k | 2); settle(e); });
        });
        editor->commit();
    }
    isSaving = false;
}
bool TypingSession::isStale(const ProElement &e) const { return !isSaving && RichText::plain(e) != saved.last().words.text; }

} // namespace amvon::editor
