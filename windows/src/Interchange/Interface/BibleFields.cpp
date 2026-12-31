#include "BibleFields.h"
#include "BibleModel.h"
#include "Core/Desktop.h"
#include "Interchange/Bible/ReferenceParser.h"
#include "Interchange/Lyrics.h"
#include "WordSearch.h"
#include <QKeyEvent>
#include <QQuickWindow>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace amvon {

namespace {
QString trimmedDashes(QString s)
{
    static const QString out = u" -–—−‑"_s;
    while (!s.isEmpty() && out.contains(s.front())) s.remove(0, 1);
    while (!s.isEmpty() && out.contains(s.back())) s.chop(1);
    return s;
}
template<class F> QString only(const QString &s, F isWanted) { QString out; for (const QChar c : s) if (isWanted(c)) out += c; return out; }
}

BibleFields::BibleFields(BibleModel *b) : page(b) {}

const Bible *BibleFields::bible() const { return page->first() ? &page->first()->bible : nullptr; }
const BiblePlace &BibleFields::spot() const { return page->spot(); }
QQuickWindow *BibleFields::window() const { return fields[0] ? fields[0]->window() : nullptr; }
bool BibleFields::isSearching() const { return WordSearch::isWorthIt(texts[3]); }
QString BibleFields::shown(Entry e) const
{
    switch (e) {
    case Entry::Book: return page->book() ? page->book()->name : QString();
    case Entry::Chapter: return spot().book.isEmpty() ? QString() : QString::number(spot().chapter);
    case Entry::Verse: return spot().book.isEmpty() ? QString() : spot().numbers();
    case Entry::Words: break;
    }
    return texts[3];
}

// MARK: The keys
void BibleFields::put(Entry e, const QString &s)
{
    if (texts[int(e)] != s) { texts[int(e)] = s; page->touch(); }
    if (auto *f = fields[int(e)].data(); f && f->property("text").toString() != s) f->setProperty("text", s);
}
void BibleFields::attach(QQuickItem *field, int entry)
{
    fields[entry] = field;
    if (field) field->setProperty("text", texts[entry]);
    if (wanted == Entry(entry)) QMetaObject::invokeMethod(this, [this, e = Entry(entry)] { if (wanted == e) focus(e); }, Qt::QueuedConnection);
}
void BibleFields::focus(Entry e, const std::optional<QString> &typing)
{
    auto *f = fields[int(e)].data();
    if (!f || !f->window()) { wanted = e; return; }
    wanted.reset();
    f->setProperty("text", typing.value_or(shown(e)));
    f->forceActiveFocus(Qt::OtherFocusReason);
    entered(int(e));
    if (!typing) QMetaObject::invokeMethod(f, "selectAll");
    else f->setProperty("cursorPosition", int(typing->size()));
}
void BibleFields::entered(int e)
{
    if (entry_ != Entry(e)) { entry_ = Entry(e); page->touch(); }
    for (int i = 0; i < 4; ++i) if (i != e && fields[i]) QMetaObject::invokeMethod(fields[i].data(), "deselect");
    settle(Entry(e));
}
void BibleFields::settle(std::optional<Entry> except)
{
    for (const auto x : {Entry::Book, Entry::Chapter, Entry::Verse}) if (x != except) put(x, shown(x));
    if (except != Entry::Book) { if (matches_) { matches_.reset(); page->touch(); } lineChapter = lineVerse = false; }
    if (trouble_ && trouble_->entry != except) { trouble_.reset(); page->touch(); }
}
void BibleFields::refresh()
{
    settle();
    if (early || !entry_ || *entry_ == Entry::Words) return;
    auto *f = fields[int(*entry_)].data();
    if (f && f->hasFocus()) QMetaObject::invokeMethod(f, "selectAll");
}
void BibleFields::reset()
{
    matches_.reset(); trouble_.reset(); hint_.reset();
    if (bible()) settle(); else for (const auto x : {Entry::Book, Entry::Chapter, Entry::Verse}) put(x, {});
}
void BibleFields::refuse(Entry e)
{
    desktop::beep();
    if (auto *f = fields[int(e)].data(); f && f->hasFocus()) QMetaObject::invokeMethod(f, "selectAll");
}
bool BibleFields::copiesVerses() const
{
    if (!bible() || page->editsLook()) return false;
    const auto *w = window();
    const auto *f = w ? w->activeFocusItem() : nullptr;
    if (!f || !f->property("selectedText").isValid()) return true;
    if (!entry_ || f != fields[int(*entry_)].data()) return false; // some other field of the window
    const auto n = f->property("selectedText").toString().size();
    const bool whole = n == f->property("text").toString().size();
    if (page->picks() && !page->picks()->isEmpty()) return n == 0 || whole;
    return *entry_ == Entry::Words ? n == 0 : !trouble_ && (n == 0 || whole);
}

// MARK: Typing
void BibleFields::type(const QString &s, Entry e)
{
    put(e, s);
    page->touch();
    if (!bible()) { if (e == Entry::Book) early = s; else early.reset(); return; }
    if (e == Entry::Book) { typeBook(s); settle(e); return; }
    if (e == Entry::Words) { page->search(); return; }
    if (hop(s)) return;
    if (e == Entry::Verse) {
        // Space goes on to the next verse, as it does with slides.
        if (s.endsWith(u' ')) if (const QString t = s.trimmed(); t.isEmpty() || t == spot().numbers()) { refresh(); page->go(1); return; }
        typeVerse(s);
        return;
    }
    qsizetype i = 0;
    while (i < s.size() && s[i].isDigit()) ++i;
    const QString n = s.left(i), rest = only(s.mid(i), [](QChar c) { return c.isDigit(); });
    typeChapter(n); settle(e);
    if (n.size() == s.size()) return;
    // “3:16” leads from the chapter to the verse by itself.
    if (n.isEmpty() || trouble_) put(e, n);
    else if (rest.isEmpty()) focus(Entry::Verse);
    else { focus(Entry::Verse, rest); type(rest, Entry::Verse); }
}
bool BibleFields::typeEarly()
{
    const auto s = std::exchange(early, {});
    if (s) type(*s, Entry::Book);
    return s.has_value();
}
/// Letters cannot belong to a number: they begin the name of the next book.
bool BibleFields::hop(const QString &s)
{
    const QString letters = only(s, [](QChar c) { return c.isLetter(); });
    if (letters.isEmpty()) return false;
    focus(Entry::Book, letters); type(letters, Entry::Book);
    return true;
}
void BibleFields::typeBook(const QString &s)
{
    const auto [name, numbers] = BookFinder::split(s);
    trouble_.reset(); hint_.reset(); lineChapter = lineVerse = false;
    const auto *b = bible();
    if (!b || name.trimmed().isEmpty()) { matches_.reset(); return; }
    QList<BookFinder::Match> found;
    for (const auto &m : page->first()->finder.find(name)) if (b->beginning(m.code)) found.append(m);
    matches_ = found;
    if (found.isEmpty()) { trouble_ = {Entry::Book, u"No such book"_s}; return; }
    const auto &f = found.first();
    said = f.said.isEmpty() ? std::nullopt : std::optional<QString>(f.said); saidChapter = false;
    page->lead(*b->beginning(f.code));
    if (numbers.isEmpty()) return;
    const auto r = references::numbers(trimmedDashes(numbers), references::isSingle(f.code) || b->book(f.code)->chapters.size() == 1);
    if (!r || r->isEmpty()) return;
    const auto range = r->first();
    typeChapter(QString::number(range.from.chapter), Entry::Book);
    if (trouble_) return;
    lineChapter = true;
    if (range.from.verse > 0) { take(range.from.verse, range.to.chapter == range.from.chapter ? range.to.verse : INT_MAX, Entry::Book); lineVerse = !trouble_; sayPsalm(); }
}
void BibleFields::typeChapter(const QString &s, Entry e)
{
    trouble_.reset();
    bool ok = false;
    const int n = s.toInt(&ok);
    const auto *k = page->book();
    if (!ok || !k) return;
    if (k->chapter(n).isEmpty()) {
        const int all = int(k->chapters.size());
        trouble_ = {e, all == 1 ? k->name + u" has one chapter"_s : n > all || n < 1 ? k->name + u" has %1 chapters"_s.arg(all) : k->name + u" %1 is not in this Bible"_s.arg(n)};
        return;
    }
    page->lead(bible()->whole({k->code, n})); saidChapter = true; sayPsalm();
}
void BibleFields::typeVerse(const QString &s)
{
    trouble_.reset();
    if (s.isEmpty()) return;
    static const QRegularExpression form(u"^\\s*(\\d*)\\s*(?:([-–—−‑])\\s*(\\d*))?\\s*$"_s);
    const auto m = form.match(s);
    if (!m.hasMatch() || (m.captured(1).isEmpty() && m.captured(2).isEmpty())) { trouble_ = {Entry::Verse, u"Type a number, or two with a dash"_s}; return; }
    bool first = false, last = false;
    int a = m.captured(1).toInt(&first), z = m.captured(3).toInt(&last);
    if (!first) a = m.captured(1).isEmpty() ? spot().from : INT_MAX;
    // “16-1” may still become “16-18”.
    take(a, last && z >= a ? z : a, Entry::Verse);
}
void BibleFields::take(int from, int to, Entry e)
{
    if (!bible()->verse(from, spot())) {
        const auto all = bible()->chapter(spot());
        trouble_ = {e, shown(Entry::Book) + u" %1 has "_s.arg(spot().chapter) + plural(all.isEmpty() ? 0 : all.last().last(), "verse")};
        return;
    }
    page->name(bible()->whole({spot().book, spot().chapter, from, qMax(from, to)}));
    if (e == Entry::Verse) sayPsalm();
}
void BibleFields::sayPsalm()
{
    hint_.reset();
    const auto *b = bible();
    if (spot().book != u"PSA" || !saidChapter || !said || !b) return;
    const auto all = b->chapter(spot());
    const bool isWhole = !all.isEmpty() && all.first().number == spot().from && spot().from == spot().to;
    const auto q = psalms::typed(isWhole ? Passage{u"PSA"_s, {Passage::Range::chapter(spot().chapter)}} : spot().passage(), *said, *b);
    if (!q || q->ranges.isEmpty()) return;
    const auto r = q->ranges.first();
    const auto there = b->whole({u"PSA"_s, r.from.chapter, qMax(1, r.from.verse), qMax(1, r.from.verse)});
    if (there == spot()) return;
    auto numbers = [isWhole](const BiblePlace &p) { return isWhole ? QString::number(p.chapter) : QString::number(p.chapter) + u':' + QString::number(p.from); };
    hint_ = Hint{*said + u' ' + numbers(spot()) + (lyrics::script(*said) == lyrics::Script::Cyrillic ? u" of a Russian Bible is "_s : u" of other Bibles is "_s) + numbers(there) + u" here"_s, there};
}
void BibleFields::useHint()
{
    if (!hint_) return;
    const auto there = hint_->place;
    hint_.reset(); page->lead(there); saidChapter = false;
    if (entry_ == Entry::Words) settle(Entry::Words); else focus(Entry::Verse);
    page->touch();
}
void BibleFields::find(const QString &s) { put(Entry::Words, s); page->search(); focus(Entry::Words, s); }

// MARK: What keys do
bool BibleFields::press(int key, int modifiers, int entry)
{
    const auto e = Entry(entry);
    const int held = modifiers & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
    if (key == Qt::Key_Backtab || (key == Qt::Key_Tab && held == Qt::ShiftModifier)) { leave(e, false); return true; }
    if ((key == Qt::Key_Return || key == Qt::Key_Enter) && held == Qt::AltModifier) { if (!hint_) return false; useHint(); return true; }
    if (held == Qt::ShiftModifier && e == Entry::Verse && (key == Qt::Key_Down || key == Qt::Key_Up)) { page->extend(key == Qt::Key_Down ? 1 : -1); return true; }
    if (held) return false;
    switch (key) {
    case Qt::Key_Tab: leave(e, true); return true;
    case Qt::Key_Return: case Qt::Key_Enter: enter(e); return true;
    case Qt::Key_Down: move(1, e); return true;
    case Qt::Key_Up: move(-1, e); return true;
    // With a verse on the screen and nothing typed since, left and right go through the text as they do with slides.
    case Qt::Key_Right: case Qt::Key_Left: if (e != Entry::Verse || !isUntouched()) return false; page->step(key == Qt::Key_Right ? 1 : -1); return true;
    case Qt::Key_PageDown: page->step(1); return true;
    case Qt::Key_PageUp: page->step(-1); return true;
    case Qt::Key_Escape: cancel(e); return true;
    default: return false;
    }
}
bool BibleFields::isUntouched() const { return !page->picks() && page->air() && page->air()->spot == spot() && texts[2] == spot().numbers(); }
void BibleFields::leave(Entry e, bool forward)
{
    if (forward && trouble_ && trouble_->entry == e) { refuse(e); return; }
    switch (e) {
    case Entry::Book: focus(forward ? Entry::Chapter : Entry::Verse); break;
    case Entry::Chapter: focus(forward ? Entry::Verse : Entry::Book); break;
    case Entry::Verse: focus(forward ? Entry::Book : Entry::Chapter); break;
    case Entry::Words: focus(Entry::Book); break;
    }
}
/// Return goes on to the next field until a verse is named, and from there to the screen, or to the other places while several are gathered.
void BibleFields::enter(Entry e)
{
    if (e == Entry::Words) { page->words->whenFound([this, e] { if (const auto *h = page->words->hit()) page->use(BibleSearch::Hit(*h)); else refuse(e); }); return; }
    if (e == Entry::Book && hasNoSuchBook()) { find(texts[0]); return; }
    if (trouble_) { refuse(e); return; }
    if (e == Entry::Book && !lineVerse) focus(lineChapter ? Entry::Verse : Entry::Chapter);
    else if (e == Entry::Chapter) focus(Entry::Verse);
    else showOrPick(e);
}
void BibleFields::showOrPick(Entry then) { if (page->picks()) { page->pick(); focus(then); } else page->show(); }
void BibleFields::cancel(Entry e)
{
    // With nothing half typed, Escape ends gathering.
    if (page->picks() && !trouble_ && (e == Entry::Words ? !isSearching() : !matches_)) { page->gather(false); return; }
    if (e == Entry::Words) { put(Entry::Words, {}); page->search(); }
    focus(Entry::Book);
}
void BibleFields::move(int d, Entry e)
{
    switch (e) {
    case Entry::Book: {
        QStringList all;
        if (matches_) for (const auto &m : *matches_) all.append(m.code); else if (bible()) for (const auto &b : bible()->books) all.append(b.code);
        const auto i = all.indexOf(spot().book);
        if (i < 0 || i + d < 0 || i + d >= all.size()) return;
        const auto kept = matches_;
        page->chooseBook(all[i + d], false);
        matches_ = kept; trouble_.reset();
        if (!kept) refresh();
        break;
    }
    case Entry::Chapter: if (const int n = page->book() ? page->book()->chapterFrom(spot().chapter, d) : 0) { page->chooseChapter(n, false); refresh(); } break;
    case Entry::Verse: page->go(d); break;
    case Entry::Words: page->words->whenFound([this, d] { page->moveHit(d); }); break;
    }
}

} // namespace amvon
