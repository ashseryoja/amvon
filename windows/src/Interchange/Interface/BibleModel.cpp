#include "BibleModel.h"
#include "BibleLook.h"
#include "Interchange/Bible/BibleFiles.h"
#include "Interchange/Bible/ReferenceParser.h"
#include "Core/Desktop.h"
#include "SiteModel.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMimeData>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace amvon {

namespace {
/// Copying on the Bible page. The keys are known by their place, because the layout may be Armenian or Russian.
class BibleKeys : public QObject {
public:
    explicit BibleKeys(BibleModel *b) : bible(b) { QCoreApplication::instance()->installEventFilter(this); }
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() != QEvent::KeyPress || !o->isWindowType() || !KeyShortcut("Ctrl+C").matches(*static_cast<QKeyEvent *>(e))) return false;
        if (KeyShortcut::isRecording || bible->model->context->ui()->mode() != BibleModel::mode || o != bible->window() || !bible->copiesVerses()) return false;
        bible->copy();
        return true;
    }
private:
    BibleModel *const bible;
};
QString trimmedDashes(QString s)
{
    static const QString out = u" -–—−‑"_s;
    while (!s.isEmpty() && out.contains(s.front())) s.remove(0, 1);
    while (!s.isEmpty() && out.contains(s.back())) s.chop(1);
    return s;
}
}

BibleModel::BibleModel(InterchangeModel *m) : model(m)
{
    pause.setSingleShot(true); pause.setInterval(60);
    bookList = new RowList({"name", "said", "chosen", "live"}, this);
    chapterList = new RowList({"number", "chosen", "live", "there"}, this);
    historyList = new RowList({"title", "chosen"}, this);
    verseList = new VerseList(this);
    hitList = new HitList(this);
    look = std::make_unique<BibleLook>(this);
    site = std::make_unique<SiteModel>(this);
    keys = std::make_unique<BibleKeys>(this);
    auto *live = m->context->live();
    connect(live, &LiveState::slideChanged, this, [this] { follow(); touch(); });
    connect(m, &InterchangeModel::optionsChanged, this, &BibleModel::touch);
    connect(&m->shelf.list, &StoreBase::changed, this, [this] { emit shelfChanged(); touch(); });
    connect(&pause, &QTimer::timeout, this, [this] {
        const auto b = first_;
        if (!b) return;
        const QString words = texts[3].trimmed(), only = onlyBook ? spot_.book : QString();
        const StopSign sign = searchSign;
        work::run(this, sign, [b, words, only, sign] { return b->search.search(words, only, 300, [sign] { return sign.isOn(); }); }, [this](const BibleSearch::Result &r) { hits_ = r.hits; total = r.total; touch(); });
    });
}
BibleModel::~BibleModel() { searchSign.stop(); }
BibleModel *BibleModel::create(QQmlEngine *, QJSEngine *) { auto *b = InterchangeModel::instance()->bible.get(); QQmlEngine::setObjectOwnership(b, QQmlEngine::CppOwnership); return b; }
QObject *BibleModel::lookObject() const { return look.get(); }
QObject *BibleModel::siteObject() const { return site.get(); }

// MARK: What the page shows
void BibleModel::touch()
{
    if (waiting) return;
    waiting = true;
    QMetaObject::invokeMethod(this, [this] { if (waiting) update(); }, Qt::QueuedConnection);
}
void BibleModel::update()
{
    waiting = false;
    const Bible *b = first_ ? &first_->bible : nullptr;
    const auto air = air_ ? std::optional<VerseSpot>(air_->spot) : std::nullopt;
    const auto *k = book();
    QList<RowList::Row> rowsOfBooks, rowsOfChapters, rowsOfHistory;
    auto addBook = [&](const QString &code, const QString &name, const QString &saidName) { rowsOfBooks.append({code, {name, saidName, code == spot_.book, air && air->book == code}}); };
    if (matches_) { for (const auto &m : *matches_) { const auto *x = b ? b->book(m.code) : nullptr; addBook(m.code, x ? x->name : m.code, m.said); } }
    else if (b) for (const auto &x : b->books) addBook(x.code, x.name, {});
    bookList->setRows(rowsOfBooks);
    if (k) for (int n = 1; n <= k->chapters.size(); ++n) rowsOfChapters.append({QString::number(n), {n, n == spot_.chapter, air && air->book == spot_.book && air->chapter == n, !k->chapters[n - 1].isEmpty()}});
    chapterList->setRows(rowsOfChapters);
    const QString now = title(spot_);
    for (const auto &r : model->options().recentPassages) rowsOfHistory.append({r, {r, r == now}});
    historyList->setRows(rowsOfHistory);
    const bool sameChapter = spot_.isSameChapter(revealed);
    verseList->show(spot_, rows(spot_), {spot_, air, airPart(), picks_});
    if (isSearching()) hitList->show(hits_, texts[3], b, {hit, air, picks_});
    emit changed();

    // A list moves only to bring a chosen row into sight, and leaves alone what is there already.
    const bool moves = !stays || *stays != spot_, filtered = matches_.has_value();
    const int bookRow = bookList->indexOf(spot_.book);
    if (bookRow >= 0 && (filtered != wasFiltered || (moves && spot_.book != revealed.book))) emit revealBook(bookRow);
    if (!spot_.book.isEmpty() && (spot_.book != revealed.book || spot_.chapter != revealed.chapter)) emit revealChapter(spot_.chapter - 1);
    if (!sameChapter) emit revealVerse(qMax(0, verseList->row(spot_.from)));
    else if (moves && spot_ != revealed) {
        // The end that moved: with Shift it may be the last verse.
        const int row = verseList->row(revealed.from == spot_.from ? spot_.to : spot_.from);
        if (row >= 0) emit revealVerse(row);
    }
    if (hit != revealedHit && (moves || hit == 0)) emit revealHit(hit);
    revealed = spot_; revealedHit = hit; wasFiltered = filtered;
}
void BibleModel::reveal()
{
    if (const int b = bookList->indexOf(spot_.book); b >= 0) emit revealBook(b);
    if (!spot_.book.isEmpty()) emit revealChapter(spot_.chapter - 1);
    emit revealVerse(qMax(0, verseList->row(spot_.from)));
    if (isSearching()) emit revealHit(hit);
}
void BibleModel::setSpot(const VerseSpot &s)
{
    if (s == spot_) return;
    spot_ = s; copied_ = 0;
    if (stays && *stays != s) stays.reset();
    touch();
}
QString BibleModel::airPart() const { return air_ && air_->parts > 1 ? u"%1 of %2"_s.arg(air_->part).arg(air_->parts) : QString(); }
QStringList BibleModel::pickTitles() const { QStringList l; if (picks_) for (const auto &s : *picks_) l.append(title(s)); return l; }
QVariantList BibleModel::shelfRows() const
{
    QVariantList l;
    for (const auto &i : model->shelf.list.items()) l.append(QVariantMap{{u"id"_s, amvon::text(i.id)}, {u"name"_s, i.name}});
    return l;
}
QString BibleModel::firstSite() const { return first_ && first_->info.site ? QUrl(*first_->info.site).host() : QString(); }
QVariant BibleModel::sampleSlide() const { const auto s = sample(spot_); return s ? QVariant::fromValue(s->slide) : QVariant(); }

// MARK: Translations
void BibleModel::start(std::function<void()> then)
{
    if (started) { if (then) then(); return; }
    started = true;
    auto id = model->options().bible;
    if (!id && hasBibles()) id = model->shelf.list.items().first().id;
    useFirst(id, [this, then] {
        if (const auto r = model->options().recentPassages; !r.isEmpty()) open(r.first());
        // What was typed while the text was being read counts.
        if (early) { const QString s = *early; early.reset(); type(s, Entry::Book); } else refresh();
        useSecond(model->options().secondBible, [this, then] {
            if (const QString p = launch::option("--pick"); !p.isEmpty()) { gather(true); for (const auto &x : p.split(u';', Qt::SkipEmptyParts)) { type(x, Entry::Book); pick(); } }
            if (const QString l = launch::option("--look"); !l.isEmpty()) { look->use(l != u"screen"); look->setPart(l == u"reference" ? 1 : 0); setEditsLook(true); }
            if (const QString q = launch::option("--query"); !q.isEmpty() && first_) { type(q, Entry::Book); if (hasNoSuchBook()) find(q); else if (launch::runs()) show(); }
            if (then) then();
        });
    });
}
void BibleModel::load(const std::optional<QUuid> &id, std::function<void(BibleText)> then)
{
    if (!id || !model->shelf.list.find(*id)) { then(nullptr); return; }
    auto *shelf = &model->shelf;
    work::run(this, {}, [shelf, id = *id] { return shelf->load(id); }, [this, then](const BibleText &b) { problem.clear(); then(b); }, [this, then](const QString &e) { problem = e; then(nullptr); });
}
void BibleModel::useFirst(const std::optional<QUuid> &id, std::function<void()> then)
{
    load(id, [this, then](const BibleText &b) {
        first_ = b;
        const auto now = b ? std::optional<QUuid>(b->info.id) : std::nullopt;
        if (model->options().bible != now) model->change([&](auto &s) { s.bible = now; });
        if (b && second_ && second_->info.id == b->info.id) { second_ = nullptr; model->change([](auto &s) { s.secondBible.reset(); }); }
        settleSpot(); touch();
        emit textReplaced();
        if (then) then();
    });
}
void BibleModel::useSecond(const std::optional<QUuid> &id, std::function<void()> then)
{
    load(first_ && id == first_->info.id ? std::nullopt : id, [this, then](const BibleText &b) {
        second_ = b;
        const auto now = b ? std::optional<QUuid>(b->info.id) : std::nullopt;
        if (model->options().secondBible != now) model->change([&](auto &s) { s.secondBible = now; });
        touch();
        if (then) then();
    });
}
void BibleModel::take(const BibleInfo &i, std::function<void()> then)
{
    started = true;
    if (first_ && !second_ && first_->bible.language != i.language) useSecond(i.id, then);
    else if (!second_ || second_->info.id != i.id) useFirst(i.id, then);
    else if (then) then();
}
void BibleModel::reload(const QUuid &id, std::function<void()> then)
{
    auto next = [this, id, then] { if (second_ && second_->info.id == id) load(id, [this, then](const BibleText &b) { second_ = b; touch(); if (then) then(); }); else if (then) then(); };
    if (first_ && first_->info.id == id) load(id, [this, next](const BibleText &b) { first_ = b; settleSpot(); touch(); emit textReplaced(); next(); }); else next();
}
void BibleModel::add(const QStringList &paths, std::function<void()> then)
{
    if (adding || paths.isEmpty()) return;
    adding = true; started = true; touch();
    auto one = std::make_shared<std::function<void(int)>>();
    *one = [this, paths, then, one](int i) {
        if (i >= paths.size()) { adding = false; touch(); if (then) then(); *one = {}; return; }
        auto *shelf = &model->shelf;
        work::run(this, {}, [shelf, path = paths[i]] { return shelf->add(path); }, [this, one, i](const BibleShelf::Added &r) {
            problem.clear();
            const auto next = [one, i] { const auto go = *one; if (go) go(i + 1); };
            if (!first_) useFirst(r.info.id, next); else if (r.isNew && !second_) useSecond(r.info.id, next); else next();
        }, [this, one, i](const QString &e) { problem = e; touch(); const auto go = *one; if (go) go(i + 1); });
    };
    const auto go = *one;
    go(0);
}
void BibleModel::drop(const QList<QUrl> &urls) { QStringList l; for (const auto &u : urls) if (u.isLocalFile()) l.append(files::standard(u.toLocalFile())); add(l); }
void BibleModel::chooseFile()
{
    desktop::choose({u"Choose a Bible: a ProPresenter module (bible.db3), USFM, OSIS, Zefania XML or SoftProjector"_s, u"Add"_s, biblefile::extensions(), u"Bibles"_s, false, true}, [this](const QStringList &l) { add(l); });
}
void BibleModel::chooseFolder() { desktop::choose({u"Choose a folder with one file for each book of a Bible"_s, u"Add"_s, {}, {}, true}, [this](const QStringList &l) { add(l); }); }
void BibleModel::removeText(const QString &id)
{
    const QUuid u(id);
    model->shelf.remove(u);
    if (second_ && second_->info.id == u) useSecond({});
    if (first_ && first_->info.id == u) useFirst(hasBibles() ? std::optional<QUuid>(model->shelf.list.items().first().id) : std::nullopt);
}
/// Another translation may not have the chosen place.
void BibleModel::settleSpot()
{
    matches_.reset(); trouble_.reset(); hint_.reset(); search();
    if (!first_) { setSpot({}); for (int i = 0; i < 3; ++i) put(Entry(i), {}); return; }
    if (!row(spot_.from, spot_)) {
        VerseSpot s;
        for (const auto &k : first_->bible.books) if (const int c = firstChapter(k)) { s = startOf(k.code, c); break; }
        setSpot(s);
    }
    settle({});
}

// MARK: Reading the text
Bible::Chapter BibleModel::rows(const VerseSpot &s) const { const auto *b = first_ ? first_->bible.book(s.book) : nullptr; return b ? b->chapter(s.chapter) : Bible::Chapter(); }
std::optional<Bible::Verse> BibleModel::row(int n, const VerseSpot &s) const { for (const auto &v : rows(s)) if (v.number <= n && v.last() >= n) return v; return {}; }
void BibleModel::whole(VerseSpot &s) const
{
    const auto all = rows(s);
    if (all.isEmpty()) return;
    const auto a = row(s.from, s).value_or(all.first()), z = row(s.to, s).value_or(all.last());
    s.from = a.number; s.to = qMax(a.number, z.last());
}
int BibleModel::firstChapter(const Bible::Book &b) const { for (int i = 0; i < b.chapters.size(); ++i) if (!b.chapters[i].isEmpty()) return i + 1; return 0; }
VerseSpot BibleModel::startOf(const QString &code, int chapter) const { VerseSpot s{code, chapter, 1, 1}; whole(s); return s; }
Passage BibleModel::passage(const VerseSpot &s) const { return {s.book, {{{s.chapter, s.from}, {s.chapter, s.to}}}}; }
QString BibleModel::title(const VerseSpot &s) const { return first_ ? first_->bible.title(passage(s)) : QString(); }
QString BibleModel::label(const VerseSpot &s) { return s.from == s.to ? QString::number(s.from) : QString::number(s.from) + u'–' + QString::number(s.to); }
QString BibleModel::shown(Entry e) const
{
    if (e == Entry::Words) return texts[3];
    if (e == Entry::Book) return bookName();
    return spot_.book.isEmpty() ? QString() : e == Entry::Chapter ? QString::number(spot_.chapter) : label(spot_);
}

// MARK: Fields
void BibleModel::put(Entry e, const QString &s)
{
    if (texts[int(e)] != s) { texts[int(e)] = s; touch(); }
    if (auto *f = fields[int(e)].data(); f && f->property("text").toString() != s) f->setProperty("text", s);
}
void BibleModel::attach(QQuickItem *field, int entry)
{
    fields[entry] = field;
    if (field) field->setProperty("text", texts[entry]);
    if (wanted == Entry(entry)) QMetaObject::invokeMethod(this, [this, e = Entry(entry)] { if (wanted == e) focus(e); }, Qt::QueuedConnection);
}
void BibleModel::focus(Entry e, const std::optional<QString> &typing)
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
void BibleModel::appear() { focus(isSearching() ? Entry::Words : Entry::Book); start(); model->loadThemes(); }
void BibleModel::entered(int e)
{
    if (entry_ != Entry(e)) { entry_ = Entry(e); touch(); }
    for (int i = 0; i < 4; ++i) if (i != e && fields[i]) QMetaObject::invokeMethod(fields[i].data(), "deselect");
    settle(Entry(e));
}
/// Fields that are left say what is chosen.
void BibleModel::settle(std::optional<Entry> except)
{
    for (const auto x : {Entry::Book, Entry::Chapter, Entry::Verse}) if (x != except) put(x, shown(x));
    if (except != Entry::Book) { if (matches_) { matches_.reset(); touch(); } lineChapter = lineVerse = false; }
    if (trouble_ && trouble_->entry != except) { trouble_.reset(); touch(); }
}
/// Shows a new choice in the field that has the keys.
void BibleModel::refresh()
{
    settle({});
    if (early || !entry_ || *entry_ == Entry::Words) return;
    auto *f = fields[int(*entry_)].data();
    if (f && f->hasFocus()) QMetaObject::invokeMethod(f, "selectAll");
}
void BibleModel::refuse(Entry e)
{
    desktop::beep();
    if (auto *f = fields[int(e)].data(); f && f->hasFocus()) QMetaObject::invokeMethod(f, "selectAll");
}

// MARK: Typing
void BibleModel::type(const QString &s, Entry e)
{
    put(e, s);
    touch();
    if (!first_) { if (e == Entry::Book) early = s; else early.reset(); return; }
    if (e == Entry::Book) { typeBook(s); settle(e); return; }
    if (e == Entry::Words) { search(); return; }
    if (hop(s)) return;
    if (e == Entry::Verse) {
        // Space goes on to the next verse, as it does with slides.
        if (s.endsWith(u' ')) if (const QString t = s.trimmed(); t.isEmpty() || t == label(spot_)) { refresh(); go(1); return; }
        typeVerse(s);
        return;
    }
    qsizetype i = 0;
    while (i < s.size() && s[i].isDigit()) ++i;
    const QString n = s.left(i);
    QString rest;
    for (const QChar c : s.mid(i)) if (c.isDigit()) rest += c;
    typeChapter(n); settle(e);
    if (n.size() == s.size()) return;
    // “3:16” leads from the chapter to the verse by itself.
    if (n.isEmpty() || trouble_) put(e, n);
    else if (rest.isEmpty()) focus(Entry::Verse);
    else { focus(Entry::Verse, rest); type(rest, Entry::Verse); }
}
/// Letters cannot belong to a number: they begin the name of the next book.
bool BibleModel::hop(const QString &s)
{
    QString letters;
    for (const QChar c : s) if (c.isLetter()) letters += c;
    if (letters.isEmpty()) return false;
    focus(Entry::Book, letters); type(letters, Entry::Book);
    return true;
}
void BibleModel::typeBook(const QString &s)
{
    const auto [name, numbers] = BookFinder::split(s);
    trouble_.reset(); hint_.reset(); lineChapter = lineVerse = false;
    if (!first_ || name.trimmed().isEmpty()) { matches_.reset(); return; }
    QList<BookFinder::Match> found;
    for (const auto &m : first_->finder.find(name)) if (const auto *k = first_->bible.book(m.code); k && firstChapter(*k)) found.append(m);
    matches_ = found;
    if (found.isEmpty()) { trouble_ = {Entry::Book, u"No such book"_s}; return; }
    const auto f = found.first();
    const auto *k = first_->bible.book(f.code);
    said = f.said.isEmpty() ? std::nullopt : std::optional<QString>(f.said); saidChapter = false;
    setSpot(startOf(f.code, firstChapter(*k)));
    if (numbers.isEmpty()) return;
    const auto r = references::numbers(trimmedDashes(numbers), references::isSingle(f.code) || k->chapters.size() == 1);
    if (!r || r->isEmpty()) return;
    const auto range = r->first();
    typeChapter(QString::number(range.from.chapter), Entry::Book);
    if (trouble_) return;
    lineChapter = true;
    if (range.from.verse > 0) { pickVerses(range.from.verse, range.to.chapter == range.from.chapter ? range.to.verse : INT_MAX, Entry::Book); lineVerse = !trouble_; sayPsalm(); }
}
void BibleModel::typeChapter(const QString &s, Entry e)
{
    trouble_.reset();
    bool ok = false;
    const int n = s.toInt(&ok);
    const auto *k = book();
    if (!ok || !k) return;
    if (k->chapter(n).isEmpty()) {
        const int all = int(k->chapters.size());
        trouble_ = {e, all == 1 ? k->name + u" has one chapter"_s : n > all || n < 1 ? k->name + u" has %1 chapters"_s.arg(all) : k->name + u" %1 is not in this Bible"_s.arg(n)};
        return;
    }
    setSpot(startOf(k->code, n)); saidChapter = true; sayPsalm();
}
void BibleModel::typeVerse(const QString &s)
{
    trouble_.reset();
    if (s.isEmpty()) return;
    static const QRegularExpression form(u"^\\s*(\\d*)\\s*(?:([-–—−‑])\\s*(\\d*))?\\s*$"_s);
    const auto m = form.match(s);
    if (!m.hasMatch() || (m.captured(1).isEmpty() && m.captured(2).isEmpty())) { trouble_ = {Entry::Verse, u"Type a number, or two with a dash"_s}; return; }
    bool first = false, last = false;
    int a = m.captured(1).toInt(&first), z = m.captured(3).toInt(&last);
    if (!first) a = m.captured(1).isEmpty() ? spot_.from : INT_MAX;
    // “16-1” may still become “16-18”.
    pickVerses(a, last && z >= a ? z : a, Entry::Verse);
}
void BibleModel::pickVerses(int a, int z, Entry e)
{
    if (!row(a, spot_)) {
        const auto all = rows(spot_);
        trouble_ = {e, bookName() + u" %1 has "_s.arg(spot_.chapter) + plural(all.isEmpty() ? 0 : all.last().last(), "verse")};
        return;
    }
    VerseSpot s{spot_.book, spot_.chapter, a, qMax(a, z)};
    whole(s); setSpot(s);
    if (e == Entry::Verse) sayPsalm();
}
void BibleModel::sayPsalm()
{
    hint_.reset();
    if (spot_.book != u"PSA" || !saidChapter || !said || !first_) return;
    const auto all = rows(spot_);
    const bool isWhole = !all.isEmpty() && all.first().number == spot_.from && spot_.from == spot_.to;
    const auto q = psalms::typed(isWhole ? Passage{u"PSA"_s, {Passage::Range::chapter(spot_.chapter)}} : passage(spot_), *said, first_->bible);
    if (!q || q->ranges.isEmpty()) return;
    const auto r = q->ranges.first();
    VerseSpot there{u"PSA"_s, r.from.chapter, qMax(1, r.from.verse), qMax(1, r.from.verse)};
    whole(there);
    if (there == spot_) return;
    auto numbers = [isWhole](const VerseSpot &s) { return isWhole ? QString::number(s.chapter) : QString::number(s.chapter) + u':' + QString::number(s.from); };
    hint_ = Hint{*said + u' ' + numbers(spot_) + (lyrics::script(*said) == lyrics::Script::Cyrillic ? u" of a Russian Bible is "_s : u" of other Bibles is "_s) + numbers(there) + u" here"_s, there};
}
void BibleModel::useHint()
{
    if (!hint_) return;
    const VerseSpot s = hint_->spot;
    hint_.reset(); setSpot(s); saidChapter = false;
    if (entry_ == Entry::Words) settle(Entry::Words); else focus(Entry::Verse);
    touch();
}

// MARK: Keys
bool BibleModel::press(int key, int modifiers, int entry)
{
    const auto e = Entry(entry);
    const int held = modifiers & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
    if (key == Qt::Key_Backtab || (key == Qt::Key_Tab && held == Qt::ShiftModifier)) { leave(e, false); return true; }
    if ((key == Qt::Key_Return || key == Qt::Key_Enter) && held == Qt::AltModifier) { if (!hint_) return false; useHint(); return true; }
    if (held == Qt::ShiftModifier && e == Entry::Verse && (key == Qt::Key_Down || key == Qt::Key_Up)) { extend(key == Qt::Key_Down ? 1 : -1); return true; }
    if (held) return false;
    switch (key) {
    case Qt::Key_Tab: leave(e, true); return true;
    case Qt::Key_Return: case Qt::Key_Enter: enter(e); return true;
    case Qt::Key_Down: move(1, e); return true;
    case Qt::Key_Up: move(-1, e); return true;
    // With a verse on the screen and nothing typed since, left and right go through the text as they do with slides.
    case Qt::Key_Right: case Qt::Key_Left: if (e != Entry::Verse || !isUntouched() || picks_) return false; step(key == Qt::Key_Right ? 1 : -1); return true;
    case Qt::Key_PageDown: step(1); return true;
    case Qt::Key_PageUp: step(-1); return true;
    case Qt::Key_Escape: cancel(e); return true;
    default: return false;
    }
}
void BibleModel::leave(Entry e, bool forward)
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
void BibleModel::enter(Entry e)
{
    switch (e) {
    case Entry::Book:
        if (hasNoSuchBook()) find(texts[0]);
        else if (trouble_) refuse(e);
        else if (lineVerse) { if (!picks_) show(); else { pick(); focus(Entry::Book); } }
        else focus(lineChapter ? Entry::Verse : Entry::Chapter);
        break;
    case Entry::Chapter: if (trouble_) refuse(e); else focus(Entry::Verse); break;
    case Entry::Verse: if (trouble_) refuse(e); else if (!picks_) show(); else { pick(); focus(Entry::Verse); } break;
    case Entry::Words:
        if (hit < 0 || hit >= hits_.size()) refuse(e);
        else { take(hits_[hit]); if (picks_) pick(); else show(); }
        break;
    }
}
void BibleModel::cancel(Entry e)
{
    // With nothing half typed, Escape ends gathering.
    if (picks_ && !trouble_ && (e == Entry::Words ? !isSearching() : !matches_)) { gather(false); return; }
    if (e == Entry::Words) { put(Entry::Words, {}); search(); }
    focus(Entry::Book);
}
void BibleModel::move(int d, Entry e)
{
    switch (e) {
    case Entry::Book: {
        QStringList all;
        if (matches_) for (const auto &m : *matches_) all.append(m.code); else if (first_) for (const auto &b : first_->bible.books) all.append(b.code);
        const auto i = all.indexOf(spot_.book);
        if (i < 0 || i + d < 0 || i + d >= all.size()) return;
        const auto kept = matches_;
        chooseBook(all[i + d], false);
        matches_ = kept; trouble_.reset();
        if (!kept) refresh();
        break;
    }
    case Entry::Chapter: {
        const auto *k = book();
        if (!k) return;
        int n = spot_.chapter + d;
        while (n >= 1 && n <= k->chapters.size() && k->chapter(n).isEmpty()) n += d;
        if (n >= 1 && n <= k->chapters.size()) { chooseChapter(n, false); refresh(); }
        break;
    }
    case Entry::Verse: go(d); break;
    case Entry::Words: if (hit + d >= 0 && hit + d < hits_.size()) { stays.reset(); hit += d; touch(); } break;
    }
}

// MARK: Choosing
void BibleModel::forgetTyped() { said.reset(); saidChapter = false; hint_.reset(); trouble_.reset(); touch(); }
void BibleModel::chooseBook(const QString &code, bool keys)
{
    const auto *k = first_ ? first_->bible.book(code) : nullptr;
    const int c = k ? firstChapter(*k) : 0;
    if (!c) return;
    forgetTyped(); setSpot(startOf(code, c));
    if (keys) focus(Entry::Chapter);
}
void BibleModel::chooseChapter(int n, bool keys)
{
    if (!book() || book()->chapter(n).isEmpty()) return;
    forgetTyped(); setSpot(startOf(spot_.book, n));
    if (keys) focus(Entry::Verse);
}
void BibleModel::chooseVerse(int n, bool upTo)
{
    const VerseSpot a = spot_;
    VerseSpot s{a.book, a.chapter, n, n};
    if (upTo) { s.from = qMin(n, a.from); s.to = qMax(n, n < a.from ? a.to : n); }
    forgetTyped(); whole(s); setSpot(s); focus(Entry::Verse);
}
void BibleModel::go(int d)
{
    if (!picks_ && air_ && air_->spot == spot_) step(d);
    else if (const auto s = neighbour(spot_, d)) { forgetTyped(); setSpot(*s); refresh(); }
}
void BibleModel::extend(int d)
{
    const auto all = rows(spot_);
    qsizetype i = all.size() - 1;
    while (i >= 0 && all[i].number > spot_.to) --i;
    if (i < 0 || i + d < 0 || i + d >= all.size() || all[i + d].number < spot_.from) return;
    setSpot({spot_.book, spot_.chapter, spot_.from, all[i + d].last()}); refresh();
}
std::optional<VerseSpot> BibleModel::neighbour(const VerseSpot &s, int d) const
{
    const auto all = rows(s);
    if (d > 0) { for (const auto &v : all) if (v.number > s.to) return VerseSpot{s.book, s.chapter, v.number, v.last()}; }
    else for (auto v = all.crbegin(); v != all.crend(); ++v) if (v->last() < s.from) return VerseSpot{s.book, s.chapter, v->number, v->last()};
    const auto *k = first_ ? first_->bible.book(s.book) : nullptr;
    if (!k) return {};
    int n = s.chapter + d;
    while (n >= 1 && n <= k->chapters.size() && k->chapter(n).isEmpty()) n += d;
    if (n < 1 || n > k->chapters.size()) return {};
    const auto c = k->chapter(n);
    const auto &v = d > 0 ? c.first() : c.last();
    return VerseSpot{s.book, n, v.number, v.last()};
}
bool BibleModel::open(const QString &reference)
{
    if (!first_) return false;
    const auto p = references::parse(reference, first_->names).passages;
    if (p.isEmpty() || p.first().ranges.isEmpty()) return false;
    const auto r = p.first().ranges.first();
    VerseSpot s{p.first().book, r.from.chapter, qMax(1, r.from.verse), qMax(1, r.from.verse)};
    if (rows(s).isEmpty()) return false;
    s.to = qMax(s.from, r.to.chapter == r.from.chapter ? r.to.verse : INT_MAX);
    whole(s); forgetTyped(); setSpot(s);
    settle(entry_ == Entry::Words ? entry_ : std::nullopt);
    return true;
}
void BibleModel::clickBook(const QString &code) { const bool isWhole = !matches_; chooseBook(code); if (isWhole) stays = spot_; }
void BibleModel::clickVerse(int n, int modifiers) { chooseVerse(n, modifiers & Qt::ShiftModifier); stays = spot_; clicked(modifiers); }
void BibleModel::clickHit(int row, int modifiers) { if (row < 0 || row >= hits_.size()) return; take(hits_[row]); stays = spot_; clicked(modifiers); }
void BibleModel::clickHistory(const QString &reference, int modifiers) { if (!open(reference)) return; clicked(modifiers); if (!isSearching()) focus(Entry::Verse); }

// MARK: Several places
void BibleModel::gather(bool on) { if (on == picks_.has_value()) return; if (on) picks_ = QList<VerseSpot>(); else picks_.reset(); copied_ = 0; touch(); }
void BibleModel::pick() { if (picks_ && !rows(spot_).isEmpty()) left(spots::toggled(spot_, *picks_)); }
void BibleModel::unpick(int row) { if (picks_ && row >= 0 && row < picks_->size()) { auto l = *picks_; l.removeAt(row); left(l); } }
std::unique_ptr<QMimeData> BibleModel::copied(int *slides)
{
    if (!first_ || rows(spot_).isEmpty()) return {};
    const auto list = picks_ && !picks_->isEmpty() ? *picks_ : QList<VerseSpot>{spot_};
    QList<ProCue> cues;
    QStringList words;
    auto d = builder(); d.fits = true;
    for (const auto &s : list) {
        QStringList texts;
        for (const auto &v : rows(s)) if (s.holds(v.number)) texts.append(v.text);
        auto o = slideOptions();
        if (!picks_ || picks_->isEmpty()) o.versesPerSlide = qMax(o.versesPerSlide, int(texts.size())); // together, as on the screen
        for (const auto &x : scripture::slides(passage(s), first_->bible, second_ ? &second_->bible : nullptr, o, excess())) {
            auto c = scripture::cue(x, o, d);
            c.setScripture(true);
            if (!x.title.isEmpty()) c.setLabel(ProLabel{x.title, {}});
            cues.append(c);
        }
        words.append(texts.join(u' ') + u'\n' + title(s));
    }
    const auto clip = SlideClip::of(cues, list.size() == 1 ? title(list[0]) : u"Bible"_s);
    if (!clip) return {};
    if (slides) *slides = clip->count();
    return std::unique_ptr<QMimeData>(clip->mimeData(words.join(u"\n\n"_s)));
}
void BibleModel::copy()
{
    int n = 0;
    auto m = copied(&n);
    if (!m) return;
    QGuiApplication::clipboard()->setMimeData(m.release());
    saved_.clear(); picks_.reset(); copied_ = n; touch();
}
bool BibleModel::copiesVerses() const
{
    if (!first_ || editing) return false;
    const auto *w = window();
    const auto *f = w ? w->activeFocusItem() : nullptr;
    if (!f || !f->property("selectedText").isValid()) return true;
    if (!entry_ || f != fields[int(*entry_)].data()) return false; // some other field of the window
    const auto n = f->property("selectedText").toString().size();
    const bool whole = n == f->property("text").toString().size();
    if (picks_ && !picks_->isEmpty()) return n == 0 || whole;
    return *entry_ == Entry::Words ? n == 0 : !trouble_ && (n == 0 || whole);
}
QQuickWindow *BibleModel::window() const { return fields[0] ? fields[0]->window() : nullptr; }

// MARK: Looking for words
void BibleModel::find(const QString &s) { put(Entry::Words, s); search(); focus(Entry::Words, s); }
void BibleModel::search()
{
    searchSign.stop(); searchSign = {}; pause.stop(); hit = 0;
    if (!isSearching() || !first_) { hits_.clear(); total = 0; } else pause.start();
    touch();
}
void BibleModel::take(const BibleSearch::Hit &h)
{
    if (const auto i = hits_.indexOf(h); i >= 0) hit = int(i);
    VerseSpot s{h.book, h.address.chapter, h.address.verse, h.address.verse};
    whole(s); forgetTyped(); setSpot(s); settle(Entry::Words); touch();
}

// MARK: On the screen
/// With a look of its own the reference always has a box.
ScriptureOptions BibleModel::slideOptions() const
{
    auto o = options();
    o.look.reset(); o.usesLook.reset();
    if (look->used() && o.reference != ScriptureOptions::Reference::None) o.reference = ScriptureOptions::Reference::Box;
    return o;
}
BibleModel::Key BibleModel::key() const
{
    const auto l = look->used();
    return {first_ ? first_->info.fingerprint : QString(), second_ ? second_->info.fingerprint : QString(), slideOptions(), look->isOwn() ? std::nullopt : model->themeSlide(options().theme), l ? std::optional<ProSize>(l->size()) : std::nullopt, scripturelook::room(l)};
}
/// With letters that must not get smaller, long verses take as many slides as they need. A box too low for a single line helps nobody, so then nothing is divided.
scripture::Excess BibleModel::excess() const
{
    const auto l = look->used();
    if (!l) return {};
    const auto e = theming::excess(*l, options().sideBySide);
    return e && e({u"A"_s}) <= 1 ? e : scripture::Excess();
}
/// The screens put the look on by themselves, so a chapter is ready sooner without it, and a change of the look leaves it as it is.
DeckBuilder BibleModel::airBuilder() const
{
    const auto l = look->used();
    if (!l) return builder();
    DeckBuilder b({}, model->ws().groupColors.items());
    b.size = l->size();
    return b;
}
DeckBuilder BibleModel::builder() const { DeckBuilder b(model->themeSlide(options().theme), model->ws().groupColors.items()); b.setLook(look->used()); return b; }
/// Verses asked for together fill a slide of their own. Otherwise slides take as many as the options say.
std::optional<std::pair<int, int>> BibleModel::together(const VerseSpot &s) const
{
    int n = 0;
    for (const auto &v : rows(s)) n += s.holds(v.number);
    if (n < 2 || n == options().versesPerSlide) return {};
    return std::pair{s.from, s.to};
}
/// The chapter as a presentation. Verses divided in the same way use the same one, so going through a chapter writes nothing.
BibleModel::Deck BibleModel::deck(const VerseSpot &s)
{
    const Key k = key();
    const auto t = together(s);
    for (qsizetype i = 0; i < decks.size(); ++i) {
        const auto &d = decks[i];
        if (!d.document || d.key != k || d.book != s.book || d.chapter != s.chapter || d.together != t) continue;
        if (!std::any_of(d.places.begin(), d.places.end(), [&](const auto &p) { return p.part == 1 && p.from == s.from; })) continue;
        decks.move(i, 0);
        return decks.first();
    }
    const auto *b = first_ ? first_->bible.book(s.book) : nullptr;
    if (!b) throw Failure(Failure::Kind::Missing, s.book);
    const auto c = scripture::chapter(s.chapter, s.book, t ? t->first : s.from, t ? t->second : s.from, first_->bible, second_ ? &second_->bible : nullptr, k.options, excess());
    const QString name = b->name + u' ' + QString::number(s.chapter);
    const Passage whole{s.book, {Passage::Range::chapter(s.chapter)}};
    const auto p = scripture::presentation(name, {{name, c.slides}}, k.options, airBuilder(), &whole, &first_->bible);
    QString error;
    auto *document = passages::open(p, *model->context, &error);
    if (!document) throw Failure(Failure::Kind::Disk, error);
    Deck d{k, s.book, s.chapter, t, document, c.slides, c.places, {}};
    for (const auto &x : p.cues) d.ids.append(x.id());
    decks.prepend(d);
    if (decks.size() > 6) decks.resize(6);
    return d;
}
void BibleModel::show(bool atEnd)
{
    if (!first_ || rows(spot_).isEmpty()) return;
    try {
        const auto d = deck(spot_);
        int at = -1;
        for (int i = 0; i < d.places.size(); ++i) if (d.places[i].from <= spot_.from && spot_.from <= d.places[i].to) { at = i; if (!atEnd) break; }
        if (at < 0 || !model->context->commands()->show(d.ids[at], d.document)) { problem = u"The slide could not be shown."_s; touch(); return; }
        problem.clear(); saved_.clear(); onAir = d; place(at, true); remember();
        if (entry_ != Entry::Words) focus(Entry::Verse);
    } catch (const Failure &e) { problem = e.text(); }
    touch();
}
void BibleModel::step(int d)
{
    if (!air_ || !onAir) { if (d > 0) show(); return; }
    const Air a = *air_;
    int at = a.index;
    const Key k = key();
    if (onAir->key != k) if (const auto n = again(a)) { onAir = n->first; at = n->second; }
    if (onAir->key == k && at + d >= 0 && at + d < onAir->ids.size()) {
        const Deck on = *onAir;
        if (model->context->commands()->show(on.ids[at + d], on.document)) { onAir = on; place(at + d); }
    } else if (const auto s = neighbour(a.spot, d)) { forgetTyped(); setSpot(*s); show(d < 0); }
}
/// The place that is on the screen, on the slides as they are made now.
std::optional<std::pair<BibleModel::Deck, int>> BibleModel::again(const Air &a)
{
    try {
        const auto d = deck(a.spot);
        for (int i = 0; i < d.places.size(); ++i) if (d.places[i].from == a.spot.from && d.places[i].to == a.spot.to && d.places[i].part == a.part) return std::pair{d, i};
        for (int i = 0; i < d.places.size(); ++i) if (d.places[i].from <= a.spot.from && a.spot.from <= d.places[i].to) return std::pair{d, i};
    } catch (const Failure &) {}
    return {};
}
void BibleModel::renew()
{
    if (!air_ || !onAir || onAir->key == key()) return;
    const auto n = again(*air_);
    if (!n) return;
    onAir = n->first;
    if (model->context->commands()->show(n->first.ids[n->second], n->first.document)) { onAir = n->first; place(n->second); }
}
void BibleModel::refit()
{
    if (!air_ || !onAir || onAir->key == key()) return;
    const Air a = *air_;
    const Deck on = *onAir;
    const auto n = again(a);
    if (n && (n->first.slides[n->second] != on.slides.value(a.index) || n->first.places[n->second] != on.places.value(a.index))) renew();
}
/// The slide was changed here, by a remote, or cleared.
void BibleModel::follow()
{
    const auto &s = model->context->live()->slide();
    const int i = s && onAir && onAir->document && files::same(s->document, onAir->document->path()) ? int(onAir->ids.indexOf(s->cueID)) : -1;
    if (i < 0) { if (air_) { air_.reset(); touch(); } return; }
    if (!air_ || air_->index != i) place(i);
}
/// Marks what is on the screen. The choice goes along if it was there before.
void BibleModel::place(int i, bool chosen)
{
    if (!onAir) return;
    const auto p = onAir->places[i];
    const Air now{{onAir->book, onAir->chapter, p.from, p.to}, p.part, p.parts, i};
    const bool along = chosen || (air_ && air_->spot == spot_);
    air_ = now;
    if (along) { setSpot(now.spot); refresh(); }
    touch();
}
void BibleModel::clear() { model->context->commands()->run(Command::clear(OutputLayer::Slide)); }
void BibleModel::remember()
{
    const QString h = title(spot_);
    if (model->options().recentPassages.value(0) == h) return;
    model->change([&](auto &s) { s.recentPassages.removeAll(h); s.recentPassages.prepend(h); s.recentPassages = s.recentPassages.mid(0, 40); });
}
void BibleModel::forgetHistory() { model->change([](auto &s) { s.recentPassages.clear(); }); }
std::optional<BibleModel::Sample> BibleModel::sample(const VerseSpot &s) const
{
    if (!first_) return {};
    auto o = slideOptions();
    o.versesPerSlide = qMax(o.versesPerSlide, s.to - s.from + 1);
    const auto all = scripture::slides(passage(s), first_->bible, second_ ? &second_->bible : nullptr, o, excess());
    if (all.isEmpty()) return {};
    auto d = builder(); d.fits = true;
    const auto slide = scripture::cue(all.first(), o, d).slide();
    if (!slide) return {};
    return Sample{look->used() ? *slide : theming::fit(model->themeSlide(model->lookTheme()), *slide), int(all.size())};
}
VerseSpot BibleModel::extreme(bool longest) const
{
    const auto all = rows(spot_);
    if (all.isEmpty()) return spot_;
    const auto less = [](const Bible::Verse &a, const Bible::Verse &b) { return a.text.size() < b.text.size(); };
    const auto v = longest ? std::max_element(all.begin(), all.end(), less) : std::min_element(all.begin(), all.end(), less);
    return {spot_.book, spot_.chapter, v->number, v->last()};
}
void BibleModel::setOption(const QString &name, const QVariant &value)
{
    const auto before = options().reference;
    model->set(u"scripture."_s + name, value);
    if (look->isOwn() && options().reference != before) renew();
    touch();
}
void BibleModel::save()
{
    if (!first_) return;
    const auto p = passage(spot_);
    const QString t = first_->bible.title(p);
    try {
        saved_ = addPresentation(model->ws(), scripture::presentation(t, {{t, scripture::slides(p, first_->bible, second_ ? &second_->bible : nullptr, slideOptions(), excess())}}, slideOptions(), builder(), &p, &first_->bible), model->library());
        problem.clear(); copied_ = 0;
    } catch (const Failure &e) { problem = e.text(); }
    touch();
}
void BibleModel::openSaved() { model->openInShow(saved_); }

} // namespace amvon
