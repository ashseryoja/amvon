#include "ShowModel.h"
#include "Core/Words.h"
#include "Core/Desktop.h"
#include "ShowKeys.h"
#include "Desk.h"
#include "LibraryModel.h"
#include "Render/ElementStyle.h"
#include "Render/EmptySlide.h"
#include <QFileInfo>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMimeData>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTextLayout>
#include <algorithm>

namespace amvon {

static ShowModel *theOne = nullptr;

// MARK: Rows
SlideList::SlideList(ShowModel *m) : RowModel(m), model(m) {}
QHash<int, QByteArray> SlideList::roleNames() const
{
    return {{KeyRole, "key"}, {NumberRole, "number"}, {PictureRole, "picture"}, {SymbolRole, "symbol"}, {CountingRole, "counting"}, {GroupNameRole, "groupName"}, {GroupColorRole, "groupColor"}, {OpensRole, "opens"},
            {ClosesRole, "closes"}, {LabelRole, "label"}, {LabelColorRole, "labelColor"}, {HotKeyRole, "hotKey"}, {EnabledRole, "isOn"}, {SignsRole, "signs"}, {WordsRole, "words"}, {SelectedRole, "picked"},
            {LiveRole, "live"}, {AnnouncedRole, "announced"}, {TypedRole, "typed"}, {MarkRole, "mark"}, {SpokenRole, "spoken"}, {ShapeRole, "shape"}};
}
void SlideList::setEntries(const QList<SlideEntry> &next)
{
    take(next, [](const SlideEntry &e) { return e.id; }, [](const SlideEntry &a, const SlideEntry &b) {
        QList<int> r;
        if (a.position != b.position) r << NumberRole << TypedRole << SpokenRole;
        if (a.info != b.info) r << PictureRole << ShapeRole << SymbolRole << CountingRole << LabelRole << LabelColorRole << HotKeyRole << EnabledRole << SignsRole << WordsRole << SpokenRole;
        if (a.group != b.group || a.indexInGroup != b.indexInGroup) r << GroupNameRole << GroupColorRole << OpensRole << ClosesRole << HotKeyRole << SpokenRole;
        return r;
    });
    places.clear();
    for (int i = 0; i < rows.size(); ++i) places.insert(rows[i].id, i);
}
static QVariantMap sign(const QString &symbol, const QString &tip, const char *tone, const QString &words = {}) { return {{QStringLiteral("symbol"), symbol}, {QStringLiteral("tip"), tip}, {QStringLiteral("tone"), QString::fromLatin1(tone)}, {QStringLiteral("words"), words}}; }
/// Small signs: what the slide starts, and what needs attention.
static QVariantList signsOf(const SlideInfo &i, const std::optional<SlideFacts> &f)
{
    QVariantList out;
    if (f && f->overflows) out.append(sign(QStringLiteral("text.badge.xmark"), QStringLiteral("The text does not fit and will be cut off"), "warn"));
    if (f && !f->missing.isEmpty()) out.append(sign(QStringLiteral("questionmark.folder"), QStringLiteral("File not found: ") + f->missing.join(QStringLiteral(", ")), "warn"));
    struct Shown { QString symbol, title; bool on; };
    QList<Shown> list;
    for (const auto &b : i.badges) {
        const auto same = std::find_if(list.begin(), list.end(), [&](const Shown &s) { return s.symbol == b.symbol; });
        if (same != list.end()) { same->title += u'\n' + b.title; same->on |= b.isEnabled; }
        else list.append({b.symbol, b.title + (b.isEnabled ? QString() : QStringLiteral(" (off)")), b.isEnabled});
    }
    for (const auto &s : list.mid(0, 4)) out.append(sign(s.symbol, s.title, s.on ? "ink3" : "ink4"));
    if (list.size() > 4) out.append(sign({}, {}, "ink3", QStringLiteral("+%1").arg(list.size() - 4)));
    if (i.transition) out.append(sign(QStringLiteral("square.on.square.dashed"), QStringLiteral("Own transition: ") + text(*i.transition), "ink3"));
    if (i.advance) {
        const bool first = i.advance->target == ProAdvance::Target::First;
        out.append(sign(first ? QStringLiteral("repeat") : QStringLiteral("forward.end"), (first ? QStringLiteral("Starts again after %1 s") : QStringLiteral("Next slide after %1 s")).arg(numbers::text(i.advance->seconds, 3)), "ink3", numbers::text(i.advance->seconds, 1)));
    }
    return out;
}
static QColor colorOf(const std::optional<ProColor> &c) { return c ? c->color() : QColor(Qt::transparent); }
QVariant SlideList::data(const QModelIndex &at, int role) const
{
    if (!at.isValid() || at.row() >= rows.size()) return {};
    const auto &e = rows[at.row()];
    const auto &i = *e.info;
    switch (role) {
    case KeyRole: return e.id;
    case NumberRole: return e.position + 1;
    case PictureRole: {
        if (!i.slide) return {};
        const auto f = model->facts(e);
        if (f && f->picture) return QVariant::fromValue(*f->picture);
        // While its look is worked out the cell stays black for a moment, rather than showing something else first.
        return !f && slidework::needsPicture(i, model->lookOf(i), model->showsMedia()) ? QVariant::fromValue(ProSlide()) : QVariant::fromValue(*i.slide);
    }
    case ShapeRole: { if (!i.slide) return 16.0 / 9; const auto z = i.slide->size(); return z.width / qMax(1.0, z.height); }
    case SymbolRole: return i.slide ? QString() : i.badges.isEmpty() ? QStringLiteral("rectangle.dashed") : i.badges.first().symbol;
    case CountingRole: return i.hasTimer;
    case GroupNameRole: return e.group.name;
    case GroupColorRole: return colorOf(e.group.color);
    case OpensRole: return e.opensGroup();
    case ClosesRole: return e.closesGroup();
    case LabelRole: return i.label ? i.label->text : QString();
    case LabelColorRole: return colorOf(i.label ? i.label->color : std::nullopt);
    case HotKeyRole: return e.key();
    case EnabledRole: return i.isEnabled;
    case SignsRole: return signsOf(i, model->facts(e));
    case WordsRole: { const auto f = model->facts(e); return f ? f->text : QString(); }
    case SelectedRole: return model->selection().contains(e.id);
    case LiveRole: return model->liveID() == e.id;
    case AnnouncedRole: return model->announcedID() == e.id;
    case TypedRole: return !model->typed().isEmpty() && model->typed() == QString::number(e.position + 1);
    case MarkRole: return model->mark().id == e.id ? int(model->mark().place) : 0;
    case SpokenRole: {
        const auto f = model->facts(e);
        QStringList s{QStringLiteral("Slide %1").arg(e.position + 1), e.group.name};
        if (i.label) s.append(i.label->text);
        if (f) s.append(f->text);
        if (model->liveID() == e.id) s.append(QStringLiteral("On air"));
        if (model->announcedID() == e.id) s.append(QStringLiteral("On air as an announcement"));
        if (!i.isEnabled) s.append(QStringLiteral("Disabled"));
        if (f && f->overflows) s.append(QStringLiteral("Text does not fit"));
        s.removeAll(QString());
        return s.join(QStringLiteral(", "));
    }
    default: return {};
    }
}

// MARK: Beginning
ShowModel::ShowModel(AppContext *c, QObject *parent) : QObject(parent), context(c), store(*c->workspace(), QStringLiteral("show"), {ShowOptions()}), list(new SlideList(this))
{
    theOne = this;
    if (store.items().isEmpty()) store.set({ShowOptions()});
    pool.setMaxThreadCount(qMax(1, QThread::idealThreadCount() / 4));
    pool.setThreadPriority(QThread::LowPriority);
    lib = new LibraryModel(this);
    auto *l = c->live();
    l->setSlideTransition(options().transition);
    for (auto *t : {&themeSoon, &versesSoon}) { t->setSingleShot(true); connect(t, &QTimer::timeout, this, &ShowModel::refreshTheme); }
    themeSoon.setInterval(30);
    versesSoon.setInterval(200);
    auto soon = [this] { themeSoon.start(); };
    connect(c->documents(), &DocumentStore::currentChanged, this, [this] { open(context->documents()->current()); });
    connect(c->documents(), &DocumentStore::selectedCuesChanged, this, &ShowModel::takeSelection);
    if (qGuiApp) connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) { if (s == Qt::ApplicationActive) lookAtFiles(); });
    connect(l, &LiveState::slideChanged, this, &ShowModel::followLive);
    connect(l, &LiveState::announcementChanged, this, &ShowModel::followLive);
    connect(l, &LiveState::lookChanged, this, soon);
    connect(l, &LiveState::scriptureLookChanged, this, [this] { versesSoon.start(); });
    connect(&c->workspace()->looks, &StoreBase::changed, this, soon);
    connect(&c->workspace()->screens, &StoreBase::changed, this, [this, soon] { soon(); emit screensChanged(); });
    connect(&c->workspace()->groupColors, &StoreBase::changed, this, &ShowModel::rebuild);
    connect(this, &ShowModel::liveChanged, this, &ShowModel::orderChanged);
    connect(this, &ShowModel::entriesChanged, this, &ShowModel::orderChanged);
    connect(&store, &StoreBase::replaced, this, [this] {
        if (store.items().isEmpty()) store.set({ShowOptions()});
        context->live()->setSlideTransition(options().transition);
        emit optionsChanged();
    });
    refreshTheme();
    open(c->documents()->current());
}
ShowModel::~ShowModel()
{
    if (stop) stop->store(true);
    pool.clear();
    pool.waitForDone();
    delete lib;
    lib = nullptr;
    if (theOne == this) theOne = nullptr;
}
ShowModel *ShowModel::instance() { return theOne; }
ShowModel *ShowModel::create(QQmlEngine *, QJSEngine *) { if (theOne) QQmlEngine::setObjectOwnership(theOne, QQmlEngine::CppOwnership); return theOne; }

void ShowModel::putOptions(ShowOptions o)
{
    auto old = options();
    if (o == old) return;
    store.set({o});
    // What the sidebar remembers concerns nobody else.
    old.source = o.source;
    old.closedFolders = o.closedFolders;
    if (o == old) return;
    if (o.transition != old.transition) context->live()->setSlideTransition(o.transition);
    emit optionsChanged();
    if (o.previewScreen != old.previewScreen) emit screensChanged();
    if (o.usesTheme != old.usesTheme || o.previewScreen != old.previewScreen) refreshTheme();
    if (o.showsMedia != old.showsMedia) collectFacts();
}

// MARK: Following the document
void ShowModel::open(PresentationDocument *d)
{
    if (d == doc && d) return;
    for (const auto &c : std::as_const(docLinks)) disconnect(c);
    docLinks.clear();
    doc = d;
    infos.clear(); known.clear(); target = {};
    list->setEntries({});
    setTyped({});
    setRows({});
    trouble = d ? d->error() : QString();
    if (d) {
        docLinks << connect(d, &PresentationDocument::contentChanged, this, &ShowModel::rebuild) << connect(d, &PresentationDocument::arrangementChanged, this, &ShowModel::rebuild)
                 << connect(d, &PresentationDocument::errorChanged, this, [this] { trouble = doc ? doc->error() : QString(); emit problemChanged(); });
    }
    if (d) rebuild(); else { followLive(); emit entriesChanged(); }
    emit documentChanged();
    emit problemChanged();
    // The place where the operator will most likely go on.
    if (const QString id = currentID(); d && !id.isEmpty()) { RowSelection r; r.select(id); setRows(r); emit reveal(list->rowOf(id), true); }
    else if (d && count()) emit reveal(0, true);
}
QHash<QString, QString> ShowModel::groupKeys() const
{
    QHash<QString, QString> r;
    for (const auto &g : context->workspace()->groupColors.items()) if (g.key && !r.contains(g.name)) r.insert(g.name, g.key->toUpper());
    return r;
}
QList<SlideEntry> ShowModel::makeEntries(const ProPresentation &p, const std::optional<QString> &arrangement, const QHash<QString, QString> &keys, QHash<QString, std::shared_ptr<const SlideInfo>> &cache)
{
    QHash<QString, const ProCue *> cues;
    cues.reserve(p.cues.size());
    for (const auto &c : p.cues) if (const auto k = keyOf(c.id()); !cues.contains(k)) cues.insert(k, &c);
    QList<SlideEntry> out;
    QHash<QString, int> seen;
    QHash<QString, std::shared_ptr<const SlideInfo>> fresh;
    const auto running = order::runningGroups(p, arrangement);
    for (int n = 0; n < running.size(); ++n) {
        const auto &g = running[n];
        QList<std::pair<QString, const ProCue *>> here;
        for (const auto &id : g.cueIDs()) if (const auto k = keyOf(id); const auto *c = cues.value(k)) here.append({k, c});
        const auto code = g.hotKey();
        const auto own = code ? ProKey::name(*code) : std::nullopt;
        const SlideEntry::Group tag{g.id(), g.name(), g.color(), own ? *own : keys.value(g.name()), n, int(here.size())};
        for (int i = 0; i < here.size(); ++i) {
            const auto &[k, c] = here[i];
            auto info = fresh.value(k);
            if (!info) { info = cache.value(k); if (!info || !(info->cue == *c)) info = std::make_shared<const SlideInfo>(*c, p.isScripture(*c)); fresh.insert(k, info); }
            const int again = seen[k]++;
            out.append({again == 0 ? k : k + u'#' + QString::number(again), int(out.size()), tag, i, info});
        }
    }
    cache = fresh;
    return out;
}
void ShowModel::rebuild()
{
    if (!doc) return;
    const auto next = makeEntries(doc->content(), doc->arrangement(), groupKeys(), infos);
    list->setEntries(next);
    tallest = 0;
    for (const auto &e : next) if (e.info->slide) { const auto s = e.info->slide->size(); const double a = s.width / qMax(1.0, s.height); tallest = tallest > 0 ? qMin(tallest, a) : a; }
    if (tallest <= 0) tallest = 16.0 / 9;
    auto left = rows;
    left.keep([this](const QString &id) { return list->rowOf(id) >= 0; });
    setRows(left);
    publishSelection();
    lib->follow(doc);
    followLive();
    collectFacts();
    emit entriesChanged();
}
const SlideEntry *ShowModel::entry(const QString &id) const { const int r = list->rowOf(id); return r < 0 ? nullptr : &entries()[r]; }
QString ShowModel::liveElsewhereName() const { return elsewhere.isEmpty() ? QString() : QFileInfo(elsewhere).completeBaseName(); }
void ShowModel::goToLive() { if (auto *d = elsewhere.isEmpty() ? nullptr : context->documents()->document(elsewhere)) context->documents()->setCurrent(d); }

void ShowModel::collectFacts()
{
    struct Work { int position; QString key; std::shared_ptr<const SlideInfo> info; std::optional<ThemeLook> look; size_t hash; };
    const bool media = showsMedia();
    QHash<QString, int> places;
    for (const auto &e : entries()) if (!places.contains(e.info->key)) places.insert(e.info->key, e.position);
    QList<Work> todo;
    for (auto i = infos.constBegin(); i != infos.constEnd(); ++i) {
        const auto &look = lookOf(**i);
        const size_t hash = qHashMulti(7, (*i)->hash, look ? look->hash : 0, (*i)->fits, media && (*i)->backdrop.has_value(), (*i)->media.size());
        if (const auto k = known.constFind(i.key()); k == known.constEnd() || k->key != hash) todo.append({places.value(i.key()), i.key(), *i, look, hash});
    }
    // What is gone is forgotten.
    known.removeIf([&](const auto &i) { return !infos.contains(i.key()); });
    if (todo.isEmpty()) return;
    std::sort(todo.begin(), todo.end(), [](const Work &a, const Work &b) { return a.position < b.position; });
    if (stop) stop->store(true);
    stop = std::make_shared<std::atomic_bool>(false);
    running = true;
    pool.start([this, todo, media, halt = stop, n = ++turn, c = context] {
        const slidework::Finder find = [c](const ProMedia &m) { return c->resolve(m); };
        for (qsizetype from = 0; from < todo.size(); from += 40) {
            QList<std::pair<QString, Known>> done;
            for (qsizetype i = from; i < qMin(from + 40, todo.size()); ++i) {
                if (halt->load()) return;
                const auto &w = todo[i];
                done.append({w.key, Known{w.hash, slidework::facts(*w.info, w.look, media, find)}});
            }
            const bool last = from + 40 >= todo.size();
            QMetaObject::invokeMethod(this, [this, done, n, last] { take(done, n); if (last && n == turn) running = false; }, Qt::QueuedConnection);
        }
    });
}
void ShowModel::lookAtFiles()
{
    struct Work { QString key; size_t hash; std::shared_ptr<const SlideInfo> info; QStringList missing; };
    QList<Work> all;
    for (auto i = infos.constBegin(); i != infos.constEnd(); ++i) if (!(*i)->media.isEmpty()) if (const auto k = known.constFind(i.key()); k != known.constEnd()) all.append({i.key(), k->key, *i, k->facts.missing});
    if (all.isEmpty()) return;
    pool.start([this, all, c = context] {
        const slidework::Finder find = [c](const ProMedia &m) { return c->resolve(m); };
        QList<std::pair<QString, size_t>> other;
        for (const auto &w : all) if (slidework::missing(*w.info, find) != w.missing) other.append({w.key, w.hash});
        if (other.isEmpty()) return;
        QMetaObject::invokeMethod(this, [this, other] {
            for (const auto &[key, hash] : other) if (const auto k = known.find(key); k != known.end() && k->key == hash) k->key = 0;
            collectFacts();
        }, Qt::QueuedConnection);
    });
}
void ShowModel::take(const QList<std::pair<QString, Known>> &done, quint64 n)
{
    if (n != turn) return;
    QHash<QString, QList<int>> changed;
    for (const auto &[key, k] : done) {
        if (!infos.contains(key)) continue;
        const auto old = known.constFind(key);
        QList<int> roles;
        const bool first = old == known.constEnd();
        if (first || old->facts.text != k.facts.text) roles << SlideList::WordsRole << SlideList::SpokenRole;
        if (first || old->facts.overflows != k.facts.overflows || old->facts.missing != k.facts.missing) roles << SlideList::SignsRole << SlideList::SpokenRole;
        if (first ? k.facts.picture.has_value() : old->facts.picture != k.facts.picture) roles << SlideList::PictureRole;
        known.insert(key, k);
        if (!roles.isEmpty()) changed.insert(key, roles);
    }
    if (changed.isEmpty()) return;
    for (int i = 0; i < count(); ++i) if (const auto r = changed.constFind(entries()[i].info->key); r != changed.constEnd()) list->touchRow(i, *r);
}
void ShowModel::refreshTheme()
{
    std::optional<ThemeReference> ref;
    if (usesTheme()) if (const auto s = previewScreen()) ref = context->look().screen(*s).theme;
    const auto slide = ref ? context->workspace()->themeSlide(ref) : std::nullopt;
    const auto next = slide ? std::optional(ThemeLook(*slide)) : std::nullopt;
    // Bible verses may have a look of their own, on every screen.
    const auto own = usesTheme() && context->live()->scriptureLook() ? std::optional(ThemeLook(*context->live()->scriptureLook(), true)) : std::nullopt;
    if (next == style_ && own == verses) return;
    style_ = next;
    verses = own;
    collectFacts();
}
std::optional<QUuid> ShowModel::previewScreen() const
{
    std::optional<QUuid> first;
    for (const auto &s : context->workspace()->screens.items()) { if (s.isStage) continue; if (s.id == options().previewScreen) return s.id; if (!first) first = s.id; }
    return first;
}
static QVariantMap screenMap(const ScreenSpec &s) { return {{QStringLiteral("id"), text(s.id)}, {QStringLiteral("name"), s.name}, {QStringLiteral("aspect"), s.size.width / qMax(1.0, s.size.height)}}; }
QVariantList ShowModel::screenList() const { QVariantList r; for (const auto &s : context->workspace()->screens.items()) if (!s.isStage) r.append(screenMap(s)); return r; }
QVariantMap ShowModel::screen() const { const auto id = previewScreen(); const auto *s = id ? context->workspace()->screens.find(*id) : nullptr; return s ? screenMap(*s) : QVariantMap(); }

// MARK: Following what is on air
void ShowModel::followLive()
{
    auto *l = context->live();
    const QString file = doc ? doc->path() : QString();
    auto place = [&](const std::optional<LiveSlide> &s) -> QString {
        if (!s || file.isEmpty() || s->document != file) return {};
        const QString k = keyOf(s->cueID);
        if (s->index >= 0 && s->index < count() && entries()[s->index].info->key == k) return entries()[s->index].id;
        const SlideEntry *best = nullptr;
        for (const auto &e : entries()) if (e.info->key == k && (!best || qAbs(e.position - s->index) < qAbs(best->position - s->index))) best = &e;
        return best ? best->id : QString();
    };
    static const QList<int> onAir{SlideList::LiveRole, SlideList::AnnouncedRole, SlideList::SpokenRole};
    const QString a = place(l->slide()), b = place(l->announcement()), other = l->slide() && !l->slide()->document.isEmpty() && l->slide()->document != file ? l->slide()->document : QString();
    const QString there = l->announcement() ? l->announcement()->document : QString();
    const QString before = currentID();
    bool changed = false;
    if (a != live) { const QString was = live; live = a; list->touchID(was, onAir); list->touchID(a, onAir); changed = true; if (!a.isEmpty()) show(list->rowOf(a)); }
    if (b != announced) { const QString was = announced; announced = b; list->touchID(was, onAir); list->touchID(b, onAir); changed = true; if (announces() && !b.isEmpty()) show(list->rowOf(b)); }
    if (other != elsewhere) { elsewhere = other; emit liveElsewhereChanged(); }
    if (there != announcedFile) { announcedFile = there; emit announcedPathChanged(); }
    // Who sees the shown slide chosen goes on from there: with Shift, with Enter, in the editor. Any other choice of the operator's stays.
    auto next = rows;
    next.follow(before, currentID());
    setRows(next);
    if (changed) emit liveChanged();
    watch();
}
/// Keeps the slides on air right while their presentation is edited: the number, the neighbours and, if wanted, the picture.
void ShowModel::watch()
{
    QSet<QString> files;
    QList<PresentationDocument *> docs;
    for (const auto *s : {&context->live()->slide(), &context->live()->announcement()})
        if (*s && !(*s)->document.isEmpty()) if (auto *d = context->documents()->opened((*s)->document); d && !docs.contains(d)) { docs.append(d); files.insert(d->path()); }
    if (files == watched) return;
    watched = files;
    for (const auto &c : std::as_const(liveLinks)) disconnect(c);
    liveLinks.clear();
    for (auto *d : docs) liveLinks << connect(d, &PresentationDocument::contentChanged, this, [this, d] { reconcile(d); }) << connect(d, &PresentationDocument::arrangementChanged, this, [this, d] { reconcile(d); })
                                    << connect(d, &QObject::destroyed, this, [this] { watched.clear(); });
}
void ShowModel::reconcile(PresentationDocument *d) { reconcile(d, false); reconcile(d, true); }
static std::optional<WireMessage> cutRecord() { ProSlide s(ProSize{16, 9}); setTransition(s, Transition{Transition::Kind::Cut, 0}); return s.raw.message(5).value_or(WireMessage()); }
void ShowModel::reconcile(PresentationDocument *d, bool announcement)
{
    auto *l = context->live();
    const auto &was = announcement ? l->announcement() : l->slide();
    if (!was || was->document != d->path()) return;
    LiveSlide s = *was;
    const auto &seq = d->sequence();
    const QString key = keyOf(s.cueID);
    int at = -1;
    for (int i = 0; i < seq.size(); ++i) if (keyOf(seq[i].cue.id()) == key && (at < 0 || qAbs(i - s.index) < qAbs(at - s.index))) at = i;
    if (at < 0) return;
    s.index = at;
    s.total = int(seq.size());
    s.groupName = seq[at].group.name();
    s.next.reset();
    s.nextFits = false;
    for (int i = at + 1; i < seq.size(); ++i) if (seq[i].cue.isEnabled()) { s.next = seq[i].cue.slide(); s.nextFits = d->content().isScripture(seq[i].cue); break; }
    if (updatesLive()) if (auto now = seq[at].cue.slide()) {
        // What is on air may carry the presentation's transition; that alone is no change.
        now->raw.setMessage(5, s.slide.raw.message(5));
        if (!(*now == s.slide)) { static const auto cut = cutRecord(); now->raw.setMessage(5, cut); s.slide = *now; s.stamp = QUuid::createUuid(); }
    }
    if (announcement) l->setAnnouncement(s); else l->setSlide(s);
}

// MARK: Showing
bool ShowModel::show(const SlideEntry &e, std::optional<bool> asAnnouncement)
{
    if (!doc || !e.info->isEnabled) { desktop::beep(); return false; }
    const bool own = announces(), on = asAnnouncement.value_or(own);
    const QString cue = e.cueID();
    const int position = e.position;
    lib->noteShown(on);
    // Recorders of timelines and macros listen to commands, and a click is one.
    if (on == own) emit context->commands()->performed(Command::slide(doc->path(), cue));
    return context->commands()->show(cue, doc, position, on);
}
void ShowModel::showSelected(std::optional<bool> asAnnouncement)
{
    for (const auto &e : entries()) if (rows.ids.contains(e.id)) { show(e, asAnnouncement); return; }
    for (const auto &e : entries()) if (e.info->isEnabled) { show(e, asAnnouncement); return; }
}
void ShowModel::liveStep(int d) { context->commands()->run(d > 0 ? Command::nextSlide() : Command::previousSlide()); }
void ShowModel::step(int d)
{
    setTyped({});
    if (!doc || lib->isBetweenPresentations()) { liveStep(d); return; }
    const auto &a = context->live()->announcement(), &s = context->live()->slide();
    if (announces()) { if (a && a->document == doc->path()) { lib->stepAnnouncement(doc, d); return; } }
    else if (s && s->document == doc->path()) { liveStep(d); return; }
    if (d <= 0) return;
    int start = 0;
    if (rows.ids.size() == 1) start = qMax(0, list->rowOf(*rows.ids.constBegin()));
    for (int i = start; i < count(); ++i) if (entries()[i].info->isEnabled) { const auto e = entries()[i]; select(e.id); show(e); return; }
    liveStep(d);
}
bool ShowModel::press(const QString &key)
{
    const auto *now = entry(currentID());
    const int here = now ? now->position : -1, group = now ? now->group.occurrence : -1;
    std::optional<SlideEntry> found, first;
    for (const auto &e : entries()) if (e.info->hotKey == key && e.info->isEnabled) { if (!first) first = e; if (e.position > here) { found = e; break; } }
    if (!found) found = first;
    if (!found) {
        first.reset();
        QSet<int> seen;
        for (const auto &e : entries()) {
            if (e.group.key != key || !e.info->isEnabled || seen.contains(e.group.occurrence)) continue;
            seen.insert(e.group.occurrence);
            if (!first) first = e;
            if (e.group.occurrence > group) { found = e; break; }
        }
        if (!found) found = first;
    }
    if (!found) return false;
    setTyped({});
    select(found->id);
    show(*found);
    return true;
}
void ShowModel::type(const QString &digit) { setTyped(digits.size() < 4 ? digits + digit : digit); }
void ShowModel::untype() { setTyped(digits.chopped(1)); }
void ShowModel::commitNumber()
{
    const int n = digits.toInt();
    setTyped({});
    if (n < 1 || n > count()) { desktop::beep(); return; }
    const auto e = entries()[n - 1];
    select(e.id);
    show(e);
}
void ShowModel::setTyped(const QString &t)
{
    if (t == digits) return;
    const int before = digits.toInt() - 1, now = t.toInt() - 1;
    digits = t;
    list->touchRow(before, {SlideList::TypedRole});
    list->touchRow(now, {SlideList::TypedRole});
    emit typedChanged();
}

// MARK: Selecting
void ShowModel::setRows(const RowSelection &r)
{
    const auto old = std::exchange(rows, r).ids;
    if (rows.ids == old) return;
    for (const auto &id : old) if (!rows.ids.contains(id)) list->touchID(id, {SlideList::SelectedRole});
    for (const auto &id : std::as_const(rows.ids)) if (!old.contains(id)) list->touchID(id, {SlideList::SelectedRole});
    publishSelection();
    emit selectionChanged();
}
void ShowModel::publishSelection() { context->documents()->setSelectedCues(targets()); }
void ShowModel::takeSelection()
{
    const auto ids = context->documents()->selectedCues();
    if (ids == targets()) return;
    const QStringList all(ids.begin(), ids.end());
    const auto keys = keysOf(all);
    if (std::any_of(entries().begin(), entries().end(), [&](const SlideEntry &e) { return keys.contains(e.info->key); })) selectCues(all);
}
void ShowModel::select(const QString &id) { auto r = rows; r.select(id); setRows(r); show(list->rowOf(id)); }
void ShowModel::click(const QString &id, Qt::KeyboardModifiers m, int count)
{
    takeKeys();
    setTyped({});
    side = Side::Slides;
    const auto *e = entry(id);
    if (!e) return;
    const auto copy = *e;
    auto next = rows;
    const bool isPlain = next.click(id, m, [this](const QString &x) { return list->rowOf(x); }, [this](int row) { return idAt(row); });
    if (!isPlain || count == 1) setRows(next);
    if (isPlain && count == (clickShows() ? 1 : 2)) show(copy);
}
void ShowModel::selectGroup(const SlideEntry &e) { RowSelection r; for (const auto &x : entries()) if (x.group.occurrence == e.group.occurrence) r.ids.insert(x.id); r.anchor = e.id; setRows(r); }
void ShowModel::selectAll() { Cues s; for (const auto &e : entries()) s.insert(e.id); setSelection(s); }
Cues ShowModel::targets(const QString &id) const
{
    Cues r;
    if (!id.isEmpty() && !rows.ids.contains(id)) { if (const auto *e = entry(id)) r.insert(e->cueID()); return r; }
    for (const auto &x : rows.ids) if (const auto *e = entry(x)) r.insert(e->cueID());
    return r;
}
void ShowModel::selectCues(const QStringList &ids)
{
    const auto keys = keysOf(ids);
    Cues seen;
    RowSelection r;
    for (const auto &e : entries()) if (keys.contains(e.info->key) && !seen.contains(e.info->key)) { seen.insert(e.info->key); r.ids.insert(e.id); if (r.anchor.isEmpty()) r.anchor = e.id; }
    setRows(r);
    if (!r.anchor.isEmpty()) show(list->rowOf(r.anchor));
}
bool ShowModel::hasFocus() const
{
    if (context->ui()->mode() != u"show") return false;
    for (const auto *w : {qobject_cast<QQuickWindow *>(QGuiApplication::focusWindow()), window.data()})
        if (const auto *i = w ? w->activeFocusItem() : nullptr; i && i->property("cursorPosition").isValid() && !i->property("readOnly").toBool()) return false;
    return true;
}
void ShowModel::clickRow(int row, int modifiers, int count)
{
    const QString id = idAt(row);
    if (id.isEmpty()) return;
    isCalm = true;
    click(id, Qt::KeyboardModifiers(modifiers), count);
    isCalm = false;
}
void ShowModel::showRow(int row) { if (const QString id = idAt(row); !id.isEmpty()) { select(id); show(*entry(id)); } }
void ShowModel::clearSelection() { side = Side::Slides; setRows({}); takeKeys(); }
void ShowModel::frame(const QList<int> &touched, bool adding)
{
    side = Side::Slides;
    auto next = rows;
    next.ids = adding ? beforeFrame : Cues();
    for (const int r : touched) if (const QString id = idAt(r); !id.isEmpty()) next.ids.insert(id);
    if (!touched.isEmpty()) next.anchor = idAt(touched.first());
    setRows(next);
}
void ShowModel::frame(const QRectF &r, int columns, const QSizeF &pitch, const QSizeF &cell, bool adding)
{
    QList<int> touched;
    const auto box = r.normalized();
    for (int line = qMax(0, int(box.top() / pitch.height())); line <= int(box.bottom() / pitch.height()); ++line)
        for (int c = 0; c < columns; ++c) if (const int i = line * columns + c; i < count() && box.intersects(QRectF(QPointF(c * pitch.width(), line * pitch.height()), cell))) touched.append(i);
    frame(touched, adding);
}
QString ShowModel::keyName(int key, quint32 scanCode, int modifiers) const
{
#ifdef Q_OS_MACOS
    scanCode = 0; // says nothing without the key's own number, which QML does not pass on
#endif
    const QKeyEvent e(QEvent::KeyPress, key, Qt::KeyboardModifiers(modifiers) & Qt::KeypadModifier, scanCode, 0, 0);
    return ShowKeys::name(KeyShortcut(e).keyCode);
}
int ShowModel::currentRow() const
{
    if (const QString id = currentID(); !id.isEmpty()) return list->rowOf(id);
    int r = -1;
    for (const auto &id : rows.ids) if (const int x = list->rowOf(id); x >= 0 && (r < 0 || x < r)) r = x;
    return r;
}
int ShowModel::mostLines(qreal width, const QFont &font) const
{
    int most = 0;
    const QFontMetricsF m(font);
    for (const auto &k : known) {
        int n = 0;
        for (const auto &line : QStringView(k.facts.text).split(u'\n')) {
            // Only lines that may be too long are laid out for real.
            if (m.horizontalAdvance(line.toString()) <= width) { ++n; continue; }
            QTextLayout l(line.toString(), font);
            l.beginLayout();
            for (auto x = l.createLine(); x.isValid(); x = l.createLine()) { x.setLineWidth(width); ++n; }
            l.endLayout();
        }
        if ((most = qMax(most, n)) >= 7) return 7;
    }
    return most;
}
static const UIRegistry::MenuItem *importer(AppContext *c) { for (const auto &i : c->ui()->menuItems()) if (i.title.startsWith(QStringLiteral("Import from ProPresenter"))) return &i; return nullptr; }
bool ShowModel::offersImport() const { return lib->presentations().isEmpty() && context->workspace()->libraries().size() < 2 && importer(context); }
void ShowModel::importLibrary() { if (const auto *i = importer(context); i && i->action) { const auto run = i->action; run(); } }

bool ShowModel::canQuickEdit(const SlideEntry &e) const { return context->quickEdit && e.info->slide && !wordBoxes(*e.info->slide).isEmpty(); }
void ShowModel::quickEdit(const QString &id)
{
    const SlideEntry *e = id.isEmpty() ? nullptr : entry(id);
    if (!e) for (const auto &x : entries()) if (rows.ids.contains(x.id)) { e = &x; break; }
    if (!e) e = entry(currentID());
    if (context->ui()->mode() != u"show" || !e || !canQuickEdit(*e)) { desktop::beep(); return; }
    const QString found = e->id;
    select(found);
    emit quickWanted(list->rowOf(found));
}
void ShowModel::openQuickEdit(int row, const QRectF &place, const QRectF &room) { if (doc && window && row >= 0 && row < count() && context->quickEdit) context->quickEdit(entries()[row].cueID(), doc, place, room, window); }

// MARK: Changing the running order
QString ShowModel::lastSelected() const { for (qsizetype i = entries().size() - 1; i >= 0; --i) if (rows.ids.contains(entries()[i].id)) return entries()[i].cueID(); return {}; }
void ShowModel::addSlide(const QString &after)
{
    if (!doc) return;
    QString near;
    if (const auto *e = entry(after)) near = e->cueID();
    if (near.isEmpty()) near = lastSelected();
    if (near.isEmpty()) if (const auto *e = entry(currentID())) near = e->cueID();
    if (near.isEmpty() && count()) near = entries().last().cueID();
    const auto *beside = near.isEmpty() ? nullptr : doc->content().cue(near);
    auto cue = ProCue::blank(options().slideSize);
    cue.setSlide(emptySlide(beside ? beside->slide() : std::nullopt, options().slideSize));
    cue = copyOf(cue);
    edit(QStringLiteral("Add slide"), [&](ProPresentation &p) { const auto s = order::spotAfter(p, near); order::insertSlides(p, {cue}, s); });
    selectCues({cue.id()});
}
void ShowModel::remove(const Cues &ids)
{
    if (ids.isEmpty()) return;
    int first = 0;
    for (const auto &e : entries()) if (ids.contains(e.cueID())) { first = e.position; break; }
    edit(ids.size() == 1 ? QStringLiteral("Delete slide") : QStringLiteral("Delete slides"), [&](ProPresentation &p) { order::deleteSlides(p, ids); });
    if (count()) select(entries()[qMin(first, count() - 1)].id);
}
void ShowModel::duplicate(const Cues &ids)
{
    QStringList made;
    edit(ids.size() == 1 ? QStringLiteral("Duplicate slide") : QStringLiteral("Duplicate slides"), [&](ProPresentation &p) { made = order::duplicateSlides(p, ids); });
    if (!made.isEmpty()) selectCues(made);
}
std::unique_ptr<QMimeData> ShowModel::dragData(const Cues &ids) const { const auto clip = doc ? SlideClip::of(QStringList(ids.begin(), ids.end()), doc->content()) : std::nullopt; return std::unique_ptr<QMimeData>(clip ? clip->mimeData() : nullptr); }
void ShowModel::copy(const Cues &ids) { if (auto m = dragData(ids)) desk::copy(m.release()); }
bool ShowModel::canPaste() const { return doc && SlideClip::isIn(desk::copied()); }
void ShowModel::paste(const QString &after)
{
    const auto clip = SlideClip::read(desk::copied());
    if (!clip || !doc) return;
    QString near;
    if (const auto *e = entry(after)) near = e->cueID();
    if (near.isEmpty()) near = lastSelected();
    if (near.isEmpty() && count()) near = entries().last().cueID();
    QStringList made;
    edit(clip->count() == 1 ? QStringLiteral("Paste slide") : QStringLiteral("Paste slides"), [&](ProPresentation &p) { made = order::paste(p, *clip, near); });
    if (!made.isEmpty()) selectCues(made);
}
void ShowModel::pasteAtEnd() { paste(count() ? entries().last().id : QString()); }
void ShowModel::setMark(const Mark &m)
{
    if (m == target) return;
    const QString was = target.id;
    target = m;
    list->touchID(was, {SlideList::MarkRole});
    list->touchID(m.id, {SlideList::MarkRole});
}
void ShowModel::drop(const Cues &ids, const Mark &at, bool copying)
{
    const auto *aim = at.place == Mark::Before || at.place == Mark::After ? entry(at.id) : nullptr;
    if (!doc || !aim) return;
    const SlideEntry t = *aim;
    const bool after = at.place == Mark::After;
    QMap<int, QList<SlideEntry>> byGroup;
    Cues chosen;
    for (const auto &e : entries()) if (ids.contains(e.id)) { byGroup[e.group.occurrence].append(e); chosen.insert(e.cueID()); }
    const auto cues = order::ordered(doc->content(), chosen);
    if (cues.isEmpty()) return;
    const bool whole = !byGroup.contains(t.group.occurrence) && std::all_of(byGroup.begin(), byGroup.end(), [](const QList<SlideEntry> &g) { return g.size() == g.first().group.count; });
    const bool edge = after ? t.closesGroup() : t.opensGroup();
    if (whole && edge && !copying) {
        const auto runs = byGroup.keys();
        const int to = t.group.occurrence + (after ? 1 : 0);
        edit(QStringLiteral("Move group"), [&](ProPresentation &p) {
            if (const auto *a = order::arrangement(p, doc->arrangement() ? doc->arrangement() : p.selectedArrangementID())) {
                // Entries that point at a group no longer in the file are not shown, so count only the others.
                const auto list = a->groupIDs();
                QList<int> real, from;
                for (int i = 0; i < list.size(); ++i) if (order::groupIndex(p, list[i]) >= 0) real.append(i);
                for (const int r : runs) if (r < real.size()) from.append(real[r]);
                order::changeArrangement(p, a->id(), [&](QStringList &l) { order::move(l, from, to < real.size() ? real[to] : int(l.size())); });
            } else {
                QStringList moving;
                for (const int r : runs) if (r < p.groups.size()) moving.append(p.groups[r].id());
                order::moveGroups(p, moving, to);
            }
        });
    } else if (copying) {
        const auto clip = SlideClip::of(cues, doc->content());
        if (!clip) return;
        QList<ProCue> made;
        for (const auto &c : clip->cues()) made.append(copyOf(c));
        edit(QStringLiteral("Copy slides"), [&](ProPresentation &p) { order::insertSlides(p, made, {t.group.id, t.indexInGroup + (after ? 1 : 0)}); });
        QStringList fresh;
        for (const auto &c : made) fresh.append(c.id());
        selectCues(fresh);
        return;
    } else {
        edit(cues.size() == 1 ? QStringLiteral("Move slide") : QStringLiteral("Move slides"), [&](ProPresentation &p) {
            const int g = order::groupIndex(p, t.group.id);
            const int i = g < 0 ? -1 : int(p.groups[g].cueIDs().indexOf(t.cueID(), 0, Qt::CaseInsensitive));
            order::moveSlides(p, cues, {t.group.id, (i < 0 ? t.indexInGroup : i) + (after ? 1 : 0)});
        });
    }
    selectCues(cues);
}

// MARK: Changing slides
void ShowModel::setEnabled(bool on, const Cues &ids) { edit(on ? QStringLiteral("Enable slides") : QStringLiteral("Disable slides"), [&](ProPresentation &p) { order::change(p, ids, [on](ProCue &c) { c.setEnabled(on); }); }); }
void ShowModel::toggleEnabled(const Cues &ids) { setEnabled(std::none_of(entries().begin(), entries().end(), [&](const SlideEntry &e) { return ids.contains(e.cueID()) && e.info->isEnabled; }), ids); }
void ShowModel::setLabel(const std::optional<ProLabel> &l, const Cues &ids) { edit(QStringLiteral("Change label"), [&](ProPresentation &p) { order::change(p, ids, [&](ProCue &c) { c.setLabel(l); }); }); }
void ShowModel::setHotKey(std::optional<int> k, const Cues &ids) { edit(QStringLiteral("Change hot key"), [&](ProPresentation &p) { order::change(p, ids, [&](ProCue &c) { c.setHotKey(k); }); }); }
void ShowModel::setTransition(const std::optional<Transition> &t, const Cues &ids)
{
    edit(QStringLiteral("Change transition"), [&](ProPresentation &p) { order::change(p, ids, [&](ProCue &c) { if (auto s = c.slide()) { amvon::setTransition(*s, t); c.setSlide(s); } }); });
}
void ShowModel::assign(const Cues &ids, const NamedColor &kind)
{
    if (!doc) return;
    const auto all = order::ordered(doc->content(), ids);
    edit(QStringLiteral("Change group"), [&](ProPresentation &p) { order::assign(p, ids, kind); });
    selectCues(all);
}
Cues ShowModel::following(const QString &id) const
{
    Cues r;
    const auto *e = entry(id);
    const bool all = !arrangementID();
    if (e) for (int i = e->position; i < count(); ++i) if (all || entries()[i].group.occurrence == e->group.occurrence) r.insert(entries()[i].cueID());
    return r;
}
void ShowModel::assignFrom(const QString &id, const NamedColor &kind)
{
    const auto *e = entry(id);
    if (!e) return;
    const QString cue = e->cueID();
    const auto ids = following(id);
    edit(QStringLiteral("Change group"), [&](ProPresentation &p) { order::assign(p, ids, kind); });
    selectCues({cue});
}
void ShowModel::setAdvance(std::optional<double> seconds, const std::optional<Cues> &ids, bool loop)
{
    QString last;
    for (const auto &e : entries()) if (e.info->isEnabled) last = e.cueID();
    edit(QStringLiteral("Change auto-advance"), [&](ProPresentation &p) {
        Cues all;
        if (ids) all = *ids; else for (const auto &c : std::as_const(p.cues)) all.insert(c.id());
        order::change(p, all, [&](ProCue &c) { c.setAdvance(seconds ? std::optional(ProAdvance{ProAdvance::Target::Next, *seconds}) : std::nullopt); });
        if (seconds && loop && !last.isEmpty() && (!ids || ids->contains(last))) order::change(p, {last}, [&](ProCue &c) { c.setAdvance(ProAdvance{ProAdvance::Target::First, *seconds}); });
    });
}
QString ShowModel::advanceSummary() const
{
    QSet<double> all;
    for (const auto &e : entries()) all.insert(e.info->advance ? e.info->advance->seconds : 0);
    if (all.isEmpty() || (all.size() == 1 && all.contains(0))) return QStringLiteral("Manual");
    return all.size() == 1 ? QStringLiteral("Every %1 s").arg(numbers::text(*all.constBegin(), 1)) : QStringLiteral("Some slides");
}
QVariantMap ShowModel::advanceStart() const
{
    std::optional<ProAdvance> first, any;
    for (const auto &e : entries()) { if (!e.info->advance) { if (!first && question.slides.contains(e.cueID())) break; continue; } if (!any) any = e.info->advance; if (question.slides.contains(e.cueID())) { first = e.info->advance; break; } }
    if (!any) for (const auto &e : entries()) if (e.info->advance) { any = e.info->advance; break; }
    const bool loop = count() && entries().last().info->advance && entries().last().info->advance->target == ProAdvance::Target::First;
    return {{QStringLiteral("seconds"), first ? first->seconds : any ? any->seconds : 5.0}, {QStringLiteral("loop"), loop}, {QStringLiteral("count"), int(question.slides.size())}};
}
void ShowModel::applyAdvance(double seconds, bool all, bool loop, bool off)
{
    const auto ids = all || question.slides.isEmpty() ? std::nullopt : std::optional(question.slides);
    dismiss();
    setAdvance(off ? std::nullopt : std::optional(seconds), ids, !off && loop);
}
void ShowModel::add(const QList<ProAction> &list, const Cues &ids) { if (!list.isEmpty()) edit(QStringLiteral("Add action"), [&](ProPresentation &p) { order::change(p, ids, [&](ProCue &c) { for (const auto &a : list) order::addAction(c, a); }); }); }
void ShowModel::add(const Command &command, const Cues &ids) { if (const auto a = actions::action(command, *context->workspace())) add(QList<ProAction>{*a}, ids); else desktop::beep(); }
void ShowModel::removeAction(const QString &id, const QString &cue) { edit(QStringLiteral("Remove action"), [&](ProPresentation &p) { order::change(p, {cue}, [&](ProCue &c) { auto l = c.actions(); l.removeIf([&](const ProAction &a) { return a.id() == id; }); c.setActions(l); }); }); }
void ShowModel::removeActions(const Cues &ids) { edit(QStringLiteral("Remove actions"), [&](ProPresentation &p) { order::change(p, ids, [](ProCue &c) { auto l = c.actions(); l.removeIf([](const ProAction &a) { return !a.is(ProAction::Slide) && !a.is(ProAction::SlideDestination); }); c.setActions(l); }); }); }
void ShowModel::toggleAction(const QString &id, const QString &cue) { edit(QStringLiteral("Switch action"), [&](ProPresentation &p) { order::change(p, {cue}, [&](ProCue &c) { auto l = c.actions(); for (auto &a : l) if (a.id() == id) a.setEnabled(!a.isEnabled()); c.setActions(l); }); }); }

QString ShowModel::here(const QString &path) const { return context->resolve(QUrl::fromLocalFile(path)).value_or(path); }
std::optional<MediaItem> ShowModel::binItem(const QString &path) const
{
    const QString p = here(path);
    for (const auto &l : context->workspace()->media.items()) if (!l.dj) for (const auto &i : l.items) if (files::same(i.path, path) || files::same(i.path, p)) return i;
    return std::nullopt;
}
QList<MediaItem> ShowModel::media(const Cues &ids) const
{
    QList<MediaItem> out;
    for (const auto &e : entries()) {
        if (!ids.contains(e.cueID())) continue;
        for (const auto &a : e.info->cue.actions())
            if (const auto i = actions::mediaItem(a); i && std::none_of(out.begin(), out.end(), [&](const MediaItem &o) { return o.kind == i->kind; })) out.append(binItem(i->path).value_or(*i));
    }
    return out;
}
static UndoHub::Step nothing(const QString &name) { return {name, [name] { return nothing(name); }}; }
/// Takes the last change of a presentation back, or makes it again, along with a change of the lists. Not when it was taken back already, for example in the editor.
static UndoHub::Step along(const QString &name, PresentationDocument *d, bool isBack)
{
    const auto turnOf = [](const PresentationDocument *x, bool back) { return back ? x->undoTurn() : x->redoTurn(); };
    return {name, [name, isBack, turnOf, turn = turnOf(d, isBack), doc = QPointer(d)]() -> UndoHub::Step {
        if (!doc) return nothing(name);
        if (turnOf(doc, isBack) == turn) { if (isBack) doc->undo(); else doc->redo(); }
        return along(name, doc, !isBack);
    }};
}
void ShowModel::changeMedia(MediaItem::Kind kind, const Cues &ids, const std::function<void(MediaItem &)> &f)
{
    if (!doc) return;
    const auto before = doc->undoTurn();
    const QString name = QStringLiteral("Change media");
    QSet<QString> paths;
    edit(name, [&](ProPresentation &p) {
        order::change(p, ids, [&](ProCue &c) {
            auto l = c.actions();
            for (auto &a : l) if (auto i = actions::mediaItem(a); i && i->kind == kind) { paths.insert(i->path); f(*i); actions::writeMediaChoices(a, *i); }
            c.setActions(l);
        });
    });
    context->undo()->step([&] { if (changeBin(paths, f) && doc->undoTurn() != before) context->undo()->add(along(name, doc, true)); });
}
bool ShowModel::changeBin(const QSet<QString> &paths, const std::function<void(MediaItem &)> &f)
{
    QSet<QString> all;
    for (const auto &p : paths) { all.insert(files::standard(p).toLower()); all.insert(files::standard(here(p)).toLower()); }
    auto has = [&](const MediaItem &i) { return all.contains(files::standard(i.path).toLower()); };
    QStringList names(paths.begin(), paths.end());
    names.sort();
    auto &bin = context->workspace()->media;
    const auto was = bin.items();
    bin.edit(QStringLiteral("Change media"), *context->undo(), [&](QList<MediaPlaylist> &lists) { for (auto &l : lists) if (!l.dj) for (auto &i : l.items) if (has(i)) f(i); }, names.join(u'|'));
    auto *l = context->live();
    if (auto m = l->media(); m && has(m->item)) { f(m->item); l->setMedia(m); }
    if (auto m = l->announcementMedia(); m && has(m->item)) { f(m->item); l->setAnnouncementMedia(m); }
    if (auto m = l->audio(); m && has(m->item)) { f(m->item); l->setAudio(m); }
    return bin.items() != was;
}
bool ShowModel::attach(const QList<MediaItem> &items, const QString &id)
{
    const auto *start = entry(id);
    if (!start || items.isEmpty()) return false;
    QStringList cues;
    for (int i = start->position; i < count(); ++i) if (const auto c = entries()[i].cueID(); !cues.contains(c, Qt::CaseInsensitive)) cues.append(c);
    QList<std::pair<QString, ProAction>> pairs;
    for (int i = 0; i < qMin(cues.size(), items.size()); ++i) pairs.append({cues[i], actions::startMedia(items[i], mediafiles::size(items[i]).value_or(options().slideSize))});
    edit(QStringLiteral("Attach media"), [&](ProPresentation &p) { for (const auto &[cue, a] : pairs) order::change(p, {cue}, [&](ProCue &c) { order::addAction(c, a); }); });
    return true;
}
void ShowModel::chooseMedia(const Cues &ids)
{
    desktop::choose(mediafiles::choice(QStringLiteral("Add to the slide"), QStringLiteral("Add"), mediafiles::all), [self = QPointer(this), ids](const QStringList &files) {
        const auto m = self ? mediafiles::item(files.first()) : std::nullopt;
        if (m) self->add(QList<ProAction>{actions::startMedia(*m, mediafiles::size(*m).value_or(self->options().slideSize))}, ids);
    });
}

// MARK: Arrangements
std::optional<QString> ShowModel::arrangementID() const
{
    if (!doc) return std::nullopt;
    const auto *a = order::arrangement(doc->content(), doc->arrangement() ? doc->arrangement() : doc->content().selectedArrangementID());
    return a ? std::optional(a->id()) : std::nullopt;
}
QString ShowModel::arrangementName() const { const auto id = arrangementID(); const auto *a = id ? order::arrangement(doc->content(), id) : nullptr; return a ? a->name() : QStringLiteral("Group order"); }
QVariantList ShowModel::orderChips() const
{
    QVariantList r;
    const auto id = arrangementID();
    const auto *a = id ? order::arrangement(doc->content(), id) : nullptr;
    if (!a) return r;
    const auto *now = entry(currentID());
    int shown = 0;
    for (const auto &g : a->groupIDs()) {
        const int i = order::groupIndex(doc->content(), g);
        const bool playing = i >= 0 && now && now->group.occurrence == shown;
        if (i >= 0) ++shown;
        const auto &all = doc->content().groups;
        r.append(QVariantMap{{QStringLiteral("name"), i < 0 ? QStringLiteral("Missing group") : all[i].name()}, {QStringLiteral("color"), i < 0 ? QColor(Qt::transparent) : colorOf(all[i].color())}, {QStringLiteral("missing"), i < 0}, {QStringLiteral("playing"), playing}});
    }
    return r;
}
QVariantList ShowModel::groupChips() const
{
    QVariantList r;
    if (doc) for (const auto &g : doc->content().groups) r.append(QVariantMap{{QStringLiteral("name"), g.name()}, {QStringLiteral("color"), colorOf(g.color())}});
    return r;
}
void ShowModel::useArrangement(const std::optional<QString> &id)
{
    if (!doc) return;
    // A playlist entry keeps its own arrangement; the file is changed only when the presentation was opened by itself.
    if (lib->setArrangement(id, doc)) doc->setArrangement(id.value_or(QString()));
    else { doc->setArrangement(std::nullopt); edit(QStringLiteral("Choose arrangement"), [&](ProPresentation &p) { p.setSelectedArrangementID(id); }); }
}
void ShowModel::newArrangement(const QString &name) { QString id; edit(QStringLiteral("New arrangement"), [&](ProPresentation &p) { id = order::addArrangement(p, name); }); if (!id.isEmpty()) useArrangement(id); }
void ShowModel::duplicateArrangement(const QString &name)
{
    const auto a = arrangementID();
    QString id;
    if (a) edit(QStringLiteral("Duplicate arrangement"), [&](ProPresentation &p) { id = order::duplicateArrangement(p, *a, name); });
    if (!id.isEmpty()) useArrangement(id);
}
void ShowModel::deleteArrangement() { const auto a = arrangementID(); if (!a) return; useArrangement(std::nullopt); edit(QStringLiteral("Delete arrangement"), [&](ProPresentation &p) { order::deleteArrangement(p, *a); }); }
void ShowModel::askForArrangement()
{
    if (!doc) return;
    const auto n = doc->content().arrangements.size();
    present(Sheet::ask(QStringLiteral("New arrangement"), n ? QStringLiteral("Arrangement %1").arg(n + 1) : QStringLiteral("Standard"), QStringLiteral("Create"), [this](const QString &name) { newArrangement(name); setShowsArrangements(true); }));
}
void ShowModel::editArrangement(const QString &name, const std::function<void(QStringList &)> &f) { if (const auto a = arrangementID()) edit(name, [&](ProPresentation &p) { order::changeArrangement(p, *a, f); }); }
void ShowModel::removeFromArrangement(int occurrence)
{
    const auto id = arrangementID();
    const auto *a = id ? order::arrangement(doc->content(), id) : nullptr;
    if (!a) return;
    const auto groups = a->groupIDs();
    int shown = 0;
    for (int i = 0; i < groups.size(); ++i) if (order::groupIndex(doc->content(), groups[i]) >= 0 && shown++ == occurrence) { removeChip(i); return; }
}
void ShowModel::removeChip(int at) { editArrangement(QStringLiteral("Remove from arrangement"), [at](QStringList &l) { if (at >= 0 && at < l.size()) l.removeAt(at); }); }
void ShowModel::moveChip(int from, int before) { editArrangement(QStringLiteral("Reorder arrangement"), [=](QStringList &l) { order::move(l, {from}, before); }); }
void ShowModel::repeatChip(int at) { editArrangement(QStringLiteral("Repeat group"), [at](QStringList &l) { if (at >= 0 && at < l.size()) { const QString id = l[at]; l.insert(at + 1, id); } }); }
void ShowModel::addChip(int group) { if (doc && group >= 0 && group < doc->content().groups.size()) { const QString id = doc->content().groups[group].id(); editArrangement(QStringLiteral("Add to arrangement"), [&](QStringList &l) { l.append(id); }); } }

// MARK: Trouble with the file
void ShowModel::reloadFromDisk() { if (doc && !doc->reloadFromDisk()) report(QStringLiteral("The file could not be read.")); }
void ShowModel::saveCopy()
{
    if (!doc) return;
    QString error;
    QPointer<PresentationDocument> old = doc;
    auto *copy = lib->files.saveCopy(doc, &error);
    if (!copy) { report(error); return; }
    if (old && !old->error().isEmpty()) old->reloadFromDisk();
    context->documents()->setCurrent(copy);
    lib->refresh();
}
void ShowModel::report(const QString &error) { present(Sheet::alert(QStringLiteral("That did not work"), error)); }

// MARK: Questions
void ShowModel::present(const Sheet &s) { if (context->ui()->mode() != u"show") context->ui()->setMode(QStringLiteral("show")); question = s; emit sheetChanged(); }
QVariantMap ShowModel::sheetMap() const
{
    static const char *names[] = {"", "name", "confirm", "advance", "hotKey", "new", "pick"};
    if (question.kind == Sheet::Kind::None) return {};
    const auto *list = question.playlist.isNull() ? nullptr : lib->playlist(question.playlist);
    return {{QStringLiteral("kind"), QString::fromLatin1(names[int(question.kind)])}, {QStringLiteral("title"), list ? QStringLiteral("Add to “%1”").arg(list->name) : question.title}, {QStringLiteral("text"), question.text},
            {QStringLiteral("button"), question.button}, {QStringLiteral("hint"), question.hint}, {QStringLiteral("isAlert"), question.isAlert}, {QStringLiteral("key"), question.key ? ProKey::name(*question.key).value_or(QString()) : QString()}};
}
void ShowModel::answer(const QVariant &value)
{
    const Sheet s = question;
    if (s.kind == Sheet::Kind::Name && value.toString().trimmed().isEmpty()) return;
    dismiss();
    if (s.kind == Sheet::Kind::Name && s.name) s.name(value.toString().trimmed());
    else if (s.kind == Sheet::Kind::Confirm && s.confirm) s.confirm();
    else if (s.kind == Sheet::Kind::HotKey && s.chosen) s.chosen(ProKey::code(value.toString()));
}
void ShowModel::dismiss() { if (question.kind == Sheet::Kind::None) return; question = {}; emit sheetChanged(); }

} // namespace amvon
