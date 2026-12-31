#include "BibleModel.h"
#include "BibleFields.h"
#include "BibleLook.h"
#include "Interchange/Bible/BibleFiles.h"
#include "Interchange/Bible/ReferenceParser.h"
#include "Core/Desktop.h"
#include "SiteModel.h"
#include "WordSearch.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMimeData>
#include <QQmlEngine>
#include <QQuickWindow>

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
        if (KeyShortcut::isRecording || bible->model->context->ui()->mode() != BibleModel::mode || o != bible->fields->window() || !bible->fields->copiesVerses()) return false;
        bible->copy();
        return true;
    }
private:
    BibleModel *const bible;
};
}

BibleModel::BibleModel(InterchangeModel *m) :
    model(m), fields(std::make_unique<BibleFields>(this)), words(std::make_unique<WordSearch>()), slides(this), look(std::make_unique<BibleLook>(this)), site(std::make_unique<SiteModel>(this)),
    keys(std::make_unique<BibleKeys>(this))
{
    bookList = new RowList({"name", "said", "chosen", "live"}, this);
    chapterList = new RowList({"number", "chosen", "live", "there"}, this);
    historyList = new RowList({"title", "chosen"}, this);
    verseList = new VerseList(this);
    hitList = new HitList(this);
    connect(m->context->live(), &LiveState::slideChanged, this, [this] { follow(); touch(); });
    connect(m, &InterchangeModel::optionsChanged, this, &BibleModel::followOptions);
    connect(&m->shelf.list, &StoreBase::changed, this, [this] { emit shelfChanged(); touch(); });
    connect(words.get(), &WordSearch::changed, this, &BibleModel::touch);
}
BibleModel::~BibleModel() = default;
BibleModel *BibleModel::create(QQmlEngine *, QJSEngine *) { auto *b = InterchangeModel::instance()->bible.get(); QQmlEngine::setObjectOwnership(b, QQmlEngine::CppOwnership); return b; }
QObject *BibleModel::fieldsObject() const { return fields.get(); }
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
    const auto air = air_ ? std::optional<BiblePlace>(air_->spot) : std::nullopt;
    const auto *k = book();
    QList<RowList::Row> rowsOfBooks, rowsOfChapters, rowsOfHistory;
    auto addBook = [&](const QString &code, const QString &name, const QString &saidName) { rowsOfBooks.append({code, {name, saidName, code == spot_.book, air && air->book == code}}); };
    const auto &matches = fields->matches();
    if (matches) { for (const auto &m : *matches) { const auto *x = b ? b->book(m.code) : nullptr; addBook(m.code, x ? x->name : m.code, m.said); } }
    else if (b) for (const auto &x : b->books) addBook(x.code, x.name, {});
    bookList->setRows(rowsOfBooks);
    if (k) for (int n = 1; n <= k->chapters.size(); ++n) rowsOfChapters.append({QString::number(n), {n, n == spot_.chapter, air && air->book == spot_.book && air->chapter == n, !k->chapters[n - 1].isEmpty()}});
    chapterList->setRows(rowsOfChapters);
    const QString now = title(spot_);
    for (const auto &r : model->options().recentPassages) rowsOfHistory.append({r, {r, r == now}});
    historyList->setRows(rowsOfHistory);
    const bool sameChapter = spot_.isSameChapter(revealed);
    verseList->show(spot_, verses(), {spot_, air, airPart(), picks_});
    const int hit = words->chosen();
    if (fields->isSearching()) hitList->show(words->hits(), fields->text(BibleFields::Entry::Words), b, {hit, air, picks_});
    emit changed();
    emit fields->changed();

    // A list moves only to bring a chosen row into sight, and leaves alone what is there already.
    const bool moves = !stays || *stays != spot_, filtered = matches.has_value();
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
    if (fields->isSearching()) emit revealHit(words->chosen());
}
QString BibleModel::airPart() const { return air_ && air_->parts > 1 ? u"%1 of %2"_s.arg(air_->part).arg(air_->parts) : QString(); }
int BibleModel::hitTotal() const { return words->total(); }
bool BibleModel::isLooking() const { return words->isRunning(); }
QStringList BibleModel::pickTitles() const { QStringList l; if (picks_) for (const auto &s : *picks_) l.append(title(s)); return l; }
QVariantList BibleModel::shelfRows() const
{
    QVariantList l;
    for (const auto &i : model->shelf.list.items()) l.append(QVariantMap{{u"id"_s, amvon::text(i.id)}, {u"name"_s, i.name}});
    return l;
}
QString BibleModel::firstSite() const { return first_ && first_->info.site ? QUrl(*first_->info.site).host() : QString(); }
QVariant BibleModel::sampleSlide() const { const auto s = slides.sample(spot_); return s ? QVariant::fromValue(s->slide) : QVariant(); }

// MARK: Translations
void BibleModel::start(std::function<void()> then)
{
    if (started) { if (then) then(); return; }
    started = true;
    auto id = model->options().bible;
    if (!id && hasBibles()) id = model->shelf.list.items().first().id;
    useFirst(id, [this, then] {
        if (const auto r = model->options().recentPassages; !r.isEmpty()) { open(r.first()); named.reset(); }
        if (!fields->typeEarly()) fields->refresh();
        useSecond(model->options().secondBible, [this, then] {
            if (const QString p = launch::option("--pick"); !p.isEmpty()) { gather(true); for (const auto &x : p.split(u';', Qt::SkipEmptyParts)) { fields->type(x, BibleFields::Entry::Book); pick(); } }
            if (const QString l = launch::option("--look"); !l.isEmpty()) { look->use(l != u"screen"); look->setPart(l == u"reference" ? 1 : 0); setEditsLook(true); }
            if (const QString q = launch::option("--query"); !q.isEmpty() && first_) { fields->type(q, BibleFields::Entry::Book); if (fields->hasNoSuchBook()) fields->find(q); else if (launch::runs()) show(); }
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
    search();
    BiblePlace p;
    if (first_) {
        const auto &b = first_->bible;
        if (b.verse(spot_.from, spot_)) p = b.whole(spot_);
        else for (const auto &k : b.books) if (const auto start = b.beginning(k.code)) { p = *start; break; }
    }
    lead(p);
    fields->reset();
}
void BibleModel::appear()
{
    fields->focus(fields->isSearching() ? BibleFields::Entry::Words : BibleFields::Entry::Book);
    start(); model->loadThemes();
}

// MARK: Choosing
void BibleModel::lead(const BiblePlace &p)
{
    if (p == spot_) return;
    spot_ = p; copied_ = 0;
    if (stays && *stays != p) stays.reset();
    touch();
}
void BibleModel::choose(const BiblePlace &p) { fields->forget(); name(p); touch(); }
void BibleModel::chooseBook(const QString &code, bool keys)
{
    const auto start = first_ ? first_->bible.beginning(code) : std::nullopt;
    if (!start) return;
    fields->forget(); lead(*start); touch();
    if (keys) fields->focus(BibleFields::Entry::Chapter);
}
void BibleModel::chooseChapter(int n, bool keys)
{
    if (!book() || book()->chapter(n).isEmpty()) return;
    fields->forget(); lead(first_->bible.whole({spot_.book, n})); touch();
    if (keys) fields->focus(BibleFields::Entry::Verse);
}
void BibleModel::chooseVerse(int n, bool upTo)
{
    if (!first_) return;
    BiblePlace p{spot_.book, spot_.chapter, n, n};
    if (upTo) { p.from = qMin(n, spot_.from); p.to = qMax(n, n < spot_.from ? spot_.to : n); }
    choose(first_->bible.whole(p)); fields->focus(BibleFields::Entry::Verse);
}
void BibleModel::go(int d)
{
    if (!picks_ && air_ && air_->spot == spot_) step(d);
    else if (const auto p = first_ ? first_->bible.neighbour(spot_, d) : std::nullopt) { choose(*p); fields->refresh(); }
}
void BibleModel::extend(int d)
{
    const auto all = verses();
    qsizetype i = all.size() - 1;
    while (i >= 0 && all[i].number > spot_.to) --i;
    if (i < 0 || i + d < 0 || i + d >= all.size() || all[i + d].number < spot_.from) return;
    name({spot_.book, spot_.chapter, spot_.from, all[i + d].last()}); fields->refresh();
}
bool BibleModel::open(const QString &reference)
{
    if (!first_) return false;
    const auto found = references::parse(reference, first_->names).passages;
    if (found.isEmpty() || found.first().ranges.isEmpty()) return false;
    const auto r = found.first().ranges.first();
    BiblePlace p{found.first().book, r.from.chapter, qMax(1, r.from.verse), qMax(1, r.from.verse)};
    if (first_->bible.chapter(p).isEmpty()) return false;
    p.to = qMax(p.from, r.to.chapter == r.from.chapter ? r.to.verse : INT_MAX);
    choose(first_->bible.whole(p));
    fields->settle(fields->entry() == BibleFields::Entry::Words ? fields->entry() : std::nullopt);
    return true;
}

// MARK: Clicks
void BibleModel::clickBook(const QString &code) { const bool isWhole = !fields->matches(); chooseBook(code); if (isWhole) stays = spot_; }
void BibleModel::clickVerse(int n, int modifiers) { const auto before = chosen(); chooseVerse(n, modifiers & Qt::ShiftModifier); stays = spot_; clicked(modifiers, before); }
void BibleModel::clickHit(int row, int modifiers)
{
    if (row < 0 || row >= words->hits().size()) return;
    const auto before = chosen();
    choose(BibleSearch::Hit(words->hits()[row])); stays = spot_; clicked(modifiers, before);
}
void BibleModel::clickHistory(const QString &reference, int modifiers)
{
    const auto before = chosen();
    if (!open(reference)) return;
    clicked(modifiers, before);
    if (!fields->isSearching()) fields->focus(BibleFields::Entry::Verse);
}

// MARK: Several places
void BibleModel::gather(bool on)
{
    if (on == picks_.has_value()) return;
    if (on) picks_ = QList<BiblePlace>(); else { picks_.reset(); named.reset(); }
    copied_ = 0; touch();
}
/// A click with Ctrl gathers without the button, and what was chosen before comes along. A plain click only gathers when that was asked for.
void BibleModel::clicked(int modifiers, const std::optional<BiblePlace> &before)
{
    if (!picks_ && modifiers & Qt::ControlModifier) { gather(true); if (before && *before != spot_) picks_ = {*before}; }
    pick();
}
void BibleModel::pick() { if (picks_ && hasVerses()) left(places::toggled(spot_, *picks_)); }
void BibleModel::unpick(int row) { if (picks_ && row >= 0 && row < picks_->size()) { auto l = *picks_; l.removeAt(row); left(l); } }
std::optional<VerseSlides::Clip> BibleModel::clip() const
{
    if (!hasVerses()) return {};
    const bool several = picks_ && !picks_->isEmpty();
    return slides.clip(several ? *picks_ : QList<BiblePlace>{spot_}, !several);
}
void BibleModel::copy()
{
    const auto c = clip();
    if (!c) return;
    QGuiApplication::clipboard()->setMimeData(c->slides.mimeData(c->words));
    saved_.clear(); gather(false); copied_ = c->slides.count(); touch();
}

// MARK: Looking for words
void BibleModel::search() { words->run(fields->text(BibleFields::Entry::Words), first_, onlyBook ? spot_.book : QString()); }
void BibleModel::choose(const BibleSearch::Hit &h)
{
    words->choose(h);
    choose(first_->bible.whole({h.book, h.address.chapter, h.address.verse, h.address.verse})); fields->settle(BibleFields::Entry::Words);
}
void BibleModel::use(const BibleSearch::Hit &h) { choose(h); if (picks_) pick(); else show(); }
void BibleModel::moveHit(int d) { stays.reset(); words->move(d); }

// MARK: On the screen
void BibleModel::show(bool atEnd)
{
    if (!hasVerses()) return;
    try {
        const auto d = slides.deck(spot_);
        const int at = d.slide(spot_.from, atEnd);
        if (at < 0 || !model->context->commands()->show(d.ids[at], d.document)) { problem = u"The slide could not be shown."_s; touch(); return; }
        problem.clear(); saved_.clear(); onAir = d; place(at, true); remember();
        if (fields->entry() != BibleFields::Entry::Words) fields->focus(BibleFields::Entry::Verse);
    } catch (const Failure &e) { problem = e.text(); }
    touch();
}
void BibleModel::step(int d)
{
    if (!air_ || !onAir) { if (d > 0) show(); return; }
    const Air a = *air_;
    int at = a.index;
    const auto k = slides.key();
    if (onAir->key != k) if (const auto n = slides.again(a.spot, a.part)) { onAir = n->first; at = n->second; }
    if (onAir->key == k && at + d >= 0 && at + d < onAir->ids.size()) {
        const auto on = *onAir;
        if (model->context->commands()->show(on.ids[at + d], on.document)) { onAir = on; place(at + d); }
    } else if (const auto p = first_ ? first_->bible.neighbour(a.spot, d) : std::nullopt) { choose(*p); show(d < 0); }
}
void BibleModel::renew()
{
    if (!air_ || !onAir || onAir->key == slides.key()) return;
    const auto n = slides.again(air_->spot, air_->part);
    if (!n) return;
    onAir = n->first;
    if (model->context->commands()->show(n->first.ids[n->second], n->first.document)) { onAir = n->first; place(n->second); }
}
void BibleModel::refit()
{
    if (!air_ || !onAir || onAir->key == slides.key()) return;
    const Air a = *air_;
    const auto on = *onAir;
    const auto n = slides.again(a.spot, a.part);
    if (n && (n->first.slides[n->second] != on.slides.value(a.index) || n->first.places[n->second] != on.places.value(a.index))) renew();
}
void BibleModel::followOptions()
{
    if (air_ && onAir && !slides.key().hasOptionsOf(onAir->key)) renew();
    touch();
}
void BibleModel::follow()
{
    const auto &s = model->context->live()->slide();
    const int i = s && onAir && onAir->document && files::same(s->document, onAir->document->path()) ? int(onAir->ids.indexOf(s->cueID)) : -1;
    if (i < 0) { if (air_) { air_.reset(); touch(); } return; }
    if (!air_ || air_->index != i) place(i);
}
void BibleModel::place(int i, bool chosen)
{
    if (!onAir) return;
    const Air now{onAir->place(i), onAir->places[i].part, onAir->places[i].parts, i};
    const bool along = chosen || (air_ && air_->spot == spot_);
    air_ = now;
    if (along) { name(now.spot); fields->refresh(); }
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
void BibleModel::setOption(const QString &name, const QVariant &value) { model->set(u"scripture."_s + name, value); }
void BibleModel::save()
{
    if (!first_) return;
    try {
        saved_ = addPresentation(model->ws(), slides.presentation(spot_), model->library());
        problem.clear(); copied_ = 0;
    } catch (const Failure &e) { problem = e.text(); }
    touch();
}
void BibleModel::openSaved() { model->openInShow(saved_); }

} // namespace amvon
