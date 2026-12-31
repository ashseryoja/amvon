#include "Tools.h"
#include "Core/Words.h"
#include "Render/RichText.h"
#include <QFile>
#include <QFileInfo>

namespace amvon {

static LiveTools *shared = nullptr;

LiveTools::LiveTools(AppContext *c, std::unique_ptr<LiveClock> k, bool runsByItself, QObject *parent)
    : QObject(parent), context(c), clock(std::move(k)), settings(new LiveToolsSettings(*c->workspace(), this)), problemsSeen(new Problems(this)),
      engine(new LiveEngine(c, settings, problemsSeen, clock.get(), runsByItself, this)), runner(new MacroRunner(c, problemsSeen, this)),
      timerList({"name", "summary", "time", "color", "phase", "canReset", "shown"}), propList({"name", "slide", "data", "live"}), macroList({"name", "symbol", "color", "shortcut"}),
      entryList({"kind", "name", "detail", "symbol", "color", "collection", "up", "down", "last"})
{
    shared = this;
    context->commands()->add([this](const Command &c) { return handle(c); });
    auto *live = context->live();
    auto *w = ws();
    connect(&w->timers, &StoreBase::changed, this, [this] { fillTimers(); fillEntries(); emit countsChanged(); emit runsChanged(); emit selectionChanged(); });
    connect(&w->props, &StoreBase::changed, this, [this] { fillProps(); fillEntries(); emit countsChanged(); emit collectionsChanged(); emit selectionChanged(); });
    connect(&w->macros, &StoreBase::changed, this, [this] { problemsSeen->recheck(ws()->macros.items()); fillMacros(); fillEntries(); emit countsChanged(); emit collectionsChanged(); emit selectionChanged(); });
    connect(settings, &LiveToolsSettings::changed, this, [this] { fillMacros(); fillEntries(); emit collectionsChanged(); emit settingsChanged(); });
    connect(live, &LiveState::timersTicked, this, &LiveTools::fillTimers);
    connect(live, &LiveState::shownTimerChanged, this, &LiveTools::fillTimers);
    connect(engine, &LiveEngine::runsChanged, this, [this] { fillTimers(); emit runsChanged(); });
    connect(live, &LiveState::propsChanged, this, [this] { fillProps(); emit propsShownChanged(); });
    connect(runner, &MacroRunner::started, this, &LiveTools::macroStarted);
    fillTimers();
    fillProps();
    fillMacros();
    fillEntries();
}
LiveTools::~LiveTools() { if (shared == this) shared = nullptr; }
LiveTools *LiveTools::instance() { return shared; }
LiveTools *LiveTools::create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(shared, QJSEngine::CppOwnership); return shared; }

// MARK: Commands

bool LiveTools::handle(const Command &c)
{
    using K = Command::Kind;
    auto missingTimer = [&] { problemsSeen->report(Problems::Problem::missing(QStringLiteral("timer"), text(c.id))); return false; };
    switch (c.kind) {
    case K::Timer: return engine->timer(c.id, c.timerCommand) || missingTimer();
    case K::ShowTimer: return engine->show(c.id, c.on) || missingTimer();
    case K::AdjustTimer: if (!engine->spec(c.id)) return missingTimer(); engine->adjust(c.id, c.by); return true;
    case K::Prop: engine->showProp(c.id, c.on); return true;
    case K::Macro: return runner->run(c.text, c.name);
    case K::ClearGroup: return clearGroup(c.id);
    default: return false;
    }
}
// Clear groups are not made here. Slides and macros from ProPresenter still use the ones that came with them.
bool LiveTools::clearGroup(const QUuid &id)
{
    const auto *found = ws()->clearGroups.find(id);
    if (!found) { problemsSeen->report(Problems::Problem::missing(QStringLiteral("clear group"), text(id))); return false; }
    const ClearGroupSpec g = *found;
    auto *live = context->live();
    if (g.stopsTimelines) {
        QStringList paths;
        auto note = [&](OutputLayer l, const std::optional<LiveSlide> &s) { if (g.layers.contains(l) && s && !s->document.isEmpty() && !paths.contains(s->document)) paths.append(s->document); };
        note(OutputLayer::Slide, live->slide());
        note(OutputLayer::Announcements, live->announcement());
        for (const auto &p : std::as_const(paths)) context->commands()->run(Command::timeline(p, false));
    }
    for (const auto l : allLayers) if (g.layers.contains(l) && live->isActive(l)) live->clear(l);
    return true;
}
void LiveTools::toggleTimer(const QString &id) { const QUuid u(id); engine->timer(u, engine->run(u).phase == TimerRun::Phase::Running ? Command::TimerCommand::Stop : Command::TimerCommand::Start); }
void LiveTools::runMacro(const QString &id) { if (const auto *m = ws()->macros.find(id)) context->commands()->run(Command::macro(m->id, m->name)); }

// MARK: Rows

static QVariant color(const ProColor &c) { return QVariant::fromValue(c.color()); }
const ProSlide &LiveTools::slideOf(const PropSpec &p) const
{
    auto &x = parsed[p.id];
    if (x.data != p.slide || x.data.isEmpty()) x = {p.slide, propArt::slide(p.slide)};
    return x.slide;
}
void LiveTools::fillTimers()
{
    static const QString phases[] = {QStringLiteral("idle"), QStringLiteral("running"), QStringLiteral("paused"), QStringLiteral("finished")};
    const auto *live = context->live();
    QList<RowList::Row> rows;
    for (const auto &s : ws()->timers.items()) {
        const auto r = engine->run(s.id);
        const auto c = live->timerColor().constFind(s.id);
        rows.append({text(s.id), {s.name, timing::summary(s), live->timerText().value(s.id), c == live->timerColor().constEnd() ? QVariant() : color(*c), phases[int(r.phase)], r != TimerRun(), live->shownTimer() && live->shownTimer()->id == s.id}});
    }
    timerList.setRows(rows);
}
void LiveTools::fillProps()
{
    QList<RowList::Row> rows;
    for (const auto &p : ws()->props.items()) {
        if (!propFilter.isEmpty() && p.collection != propFilter) continue;
        // A slide is compared by the data it was read from.
        const int before = propList.indexOf(text(p.id));
        const QVariant slide = before >= 0 && propList.rows()[before].values[2].toByteArray() == p.slide ? propList.rows()[before].values[1] : QVariant::fromValue(slideOf(p));
        rows.append({text(p.id), {p.name, slide, p.slide, context->live()->props().contains(p.id)}});
    }
    propList.setRows(rows);
}
void LiveTools::fillMacros()
{
    const SearchText wanted(macroSearched);
    QList<RowList::Row> rows;
    for (const auto &m : ws()->macros.items()) {
        if ((!macroFilter.isEmpty() && m.collection != macroFilter) || !wanted.matches(m.name)) continue;
        rows.append({m.id, {m.name, symbol(m.symbol), color(m.color), settings->config().macroShortcuts.value(m.id).title()}});
    }
    macroList.setRows(rows);
}
void LiveTools::fillEntries()
{
    struct Item { QString id, name, detail, symbol; QVariant color; QString collection; };
    QList<Item> items;
    QStringList names{QString()};
    switch (page) {
    case ToolSection::Timers: for (const auto &t : ws()->timers.items()) items.append({text(t.id), t.name, timing::summary(t), QStringLiteral("timer"), {}, {}}); break;
    case ToolSection::Props: names = propCollections(); for (const auto &p : ws()->props.items()) items.append({text(p.id), p.name, {}, QStringLiteral("seal"), {}, p.collection}); break;
    case ToolSection::Macros: names = macroCollections(); for (const auto &m : ws()->macros.items()) items.append({m.id, m.name, {}, symbol(m.symbol), color(m.color), m.collection}); break;
    }
    QList<RowList::Row> rows;
    for (qsizetype n = 0; n < names.size(); ++n) {
        if (names.size() > 1) rows.append({QStringLiteral("collection/") + names[n], {QStringLiteral("header"), names[n], QString(), QString(), QVariant(), names[n], n > 0, false, false}});
        QList<const Item *> own;
        for (const auto &i : std::as_const(items)) if (names.size() == 1 || i.collection == names[n]) own.append(&i);
        for (qsizetype i = 0; i < own.size(); ++i)
            rows.append({own[i]->id, {QStringLiteral("row"), own[i]->name.isEmpty() ? QStringLiteral("Untitled") : own[i]->name, own[i]->detail, own[i]->symbol, own[i]->color, own[i]->collection, i > 0, i + 1 < own.size(), n + 1 == names.size() && i + 1 == own.size()}});
    }
    entryList.setRows(rows);
}
bool LiveTools::anyRunning() const { for (const auto &t : ws()->timers.items()) if (engine->run(t.id).phase == TimerRun::Phase::Running) return true; return false; }
bool LiveTools::allRunning() const { for (const auto &t : ws()->timers.items()) if (engine->run(t.id).phase != TimerRun::Phase::Running) return false; return true; }

// MARK: Which one is open

void LiveTools::setSectionName(const QString &s)
{
    const auto p = sectionOf(s);
    if (p == page) return;
    page = p;
    fillEntries();
    emit selectionChanged();
}
QString LiveTools::selected() const
{
    const QString id = open.value(int(page));
    for (const auto &r : entryList.rows()) if (r.key == id) return id;
    for (const auto &r : entryList.rows()) if (r.values.first().toString() == u"row") return r.key;
    return {};
}
void LiveTools::select(const QString &id) { if (open.value(int(page)) == id) return; open[int(page)] = id; emit selectionChanged(); }
void LiveTools::edit(const QString &section, const QString &id)
{
    if (!id.isEmpty()) open[int(sectionOf(section))] = id;
    setSectionName(section);
    emit selectionChanged();
    context->ui()->openWindow(QStringLiteral("live-tools"));
}
void LiveTools::editLook()
{
    editingLook = true;
    emit isEditingLookChanged();
    context->ui()->setMode(QStringLiteral("show"));
    context->ui()->setTool(QStringLiteral("timers"));
    context->ui()->openWindow(QStringLiteral("main"));
}

// MARK: Order, copies, deleting

template<class L> static typename L::ID keyIn(const L &, const QString &s) { return typename L::ID(s); }
/// Timers are one list without collections.
template<class T> static QString collectionOf(const T &x) { if constexpr (requires { x.collection; }) return x.collection; else return {}; }
template<class T> static void setCollection(T &x, const QString &c) { if constexpr (requires { x.collection; }) x.collection = c; }

void LiveTools::move(const QString &section, const QString &id, const QString &before)
{
    with(sectionOf(section), [&](auto l) { l.moveBefore(keyIn(l, id), before.isEmpty() ? std::nullopt : std::optional(keyIn(l, before))); });
}
void LiveTools::shift(const QString &id, int by)
{
    // Its neighbours are the ones of the same collection.
    with(page, [&](auto l) { if (const auto *x = l.find(keyIn(l, id))) l.move(x->id, by, [c = collectionOf(*x)](const auto &o) { return collectionOf(o) == c; }); });
}
void LiveTools::duplicate(const QString &section, const QString &id)
{
    const auto s = sectionOf(section);
    QString made;
    undo().step([&] {
        made = with(s, [&](auto l) { const auto n = l.duplicate(keyIn(l, id)); return n ? text(*n) : QString(); });
        if (s == ToolSection::Timers && !made.isEmpty() && settings->hasStyle(QUuid(id))) settings->setStyle(QStringLiteral("Duplicate timer"), undo(), settings->style(QUuid(id)), QUuid(made));
    });
    if (made.isEmpty()) return;
    open[int(s)] = made;
    emit selectionChanged();
}
/// With its own look or shortcut, which come back with it.
void LiveTools::remove(const QString &section, const QString &id)
{
    const auto s = sectionOf(section);
    if (!with(s, [&](auto l) { return l.find(keyIn(l, id)) != nullptr; })) return;
    const QString n = name(section, id), was = n.isEmpty() ? QStringLiteral("Untitled") : n;
    undo().step([&] {
        if (s == ToolSection::Timers) settings->setStyle(QStringLiteral("Delete timer"), undo(), std::nullopt, QUuid(id));
        if (s == ToolSection::Macros) settings->setShortcut(QStringLiteral("Delete macro"), undo(), std::nullopt, id);
        with(s, [&](auto l) { l.remove(keyIn(l, id)); });
    });
    parsed.remove(QUuid(id));
    engine->update();
    context->postUndoable(QStringLiteral("Deleted “%1”.").arg(was));
}
QString LiveTools::name(const QString &section, const QString &id) const { return with(sectionOf(section), [&](auto l) { const auto *x = l.find(keyIn(l, id)); return x ? x->name : QString(); }); }
QString LiveTools::warning(const QString &section, const QString &id) const
{
    using K = Command::Kind;
    const auto s = sectionOf(section);
    const auto &all = ws()->macros.items();
    int n = 0;
    for (const auto &m : all) {
        if (s == ToolSection::Macros && m.id == id) continue;
        for (const auto &c : m.commands) {
            const bool uses = s == ToolSection::Timers ? (c.kind == K::Timer || c.kind == K::ShowTimer || c.kind == K::AdjustTimer) && c.id == QUuid(id)
                            : s == ToolSection::Props ? c.kind == K::Prop && c.id == QUuid(id) : false;
            const auto *found = s == ToolSection::Macros && c.kind == K::Macro ? macros::find(c.text, c.name, all) : nullptr;
            if (uses || (found && found->id == id)) { ++n; break; }
        }
    }
    QStringList w;
    if (s == ToolSection::Macros) w.append(QStringLiteral("Slides that use it will do nothing."));
    if (n > 0) w.append(QStringLiteral("%1 macro%2 it and will skip that step.").arg(QString::number(n), n == 1 ? QStringLiteral(" uses") : QStringLiteral("s use")));
    return w.join(u' ');
}
void LiveTools::openPropInEditor(const QString &id)
{
    const QUuid u(id);
    const auto *p = ws()->props.find(u);
    if (!p || !context->editSlide) return;
    context->editSlide(p->name, slideOf(*p), [t = QPointer<LiveTools>(this), u](const ProSlide &s) { if (t) t->props().change(u, [&](PropSpec &x) { x.slide = s.raw.encoded(); }, QStringLiteral("slide")); });
}
void LiveTools::openLookInEditor()
{
    if (!context->editSlide) return;
    const ProSlide s = timerArt::shown(timerArt::slide(settings->config().timerLook, propArt::canvas(*ws())), timerArt::sample);
    context->editSlide(QStringLiteral("Timer look"), s, [t = QPointer<LiveTools>(this)](const ProSlide &n) {
        if (t) t->settings->change(QStringLiteral("Change timer look"), t->undo(), [](LiveToolsConfig &c) -> auto & { return c.timerLook.slide; }, timerArt::repaired(n).raw.encoded(), QStringLiteral("look/slide"));
    });
}

// MARK: New ones

/// Behind all others, under exactly this name: it was typed, or a song looks for it.
template<class T> static void append(const EditedList<T> &list, const T &x) { list.store.edit(QStringLiteral("Add ") + list.noun, list.undo, [&](QList<T> &l) { l.append(x); }); }
TimerSpec LiveTools::newTimer() const
{
    const auto &d = settings->config().defaults;
    TimerSpec t;
    t.name = timers().free(QStringLiteral("Timer"));
    t.kind = TimerSpec::Kind::countdown(d.timerSeconds);
    t.allowsOverrun = d.timerOverrun;
    return t;
}
QUuid LiveTools::addTimer(const std::optional<TimerSpec> &given)
{
    TimerSpec t = given ? *given : newTimer();
    t.name = t.name.trimmed();
    if (t.name.isEmpty()) t.name = newTimer().name;
    append(timers(), t);
    return t.id;
}
QUuid LiveTools::addProp(const QString &name, const ProSlide &slide)
{
    const auto &c = settings->config();
    PropSpec p;
    p.name = props().free(name);
    p.slide = slide.raw.encoded();
    p.transition = c.defaults.propTransition;
    p.autoClearAfter = c.defaults.propAutoClear;
    if (!c.propCollections.isEmpty()) p.collection = c.propCollections.first();
    else if (!ws()->props.items().isEmpty()) p.collection = ws()->props.items().last().collection;
    append(props(), p);
    return p.id;
}
QString LiveTools::addMacro(const QString &id, const QString &name, const QString &collection)
{
    MacroSpec m;
    m.name = name.isEmpty() ? macros().free(QStringLiteral("Macro")) : name;
    m.symbol = QStringLiteral("bolt");
    m.color = ProColor(0.55, 0.62, 0.95);
    if (!id.isEmpty()) m.id = id;
    const auto &order = settings->config().macroCollections;
    if (!collection.isEmpty()) m.collection = collection;
    else if (!order.isEmpty()) m.collection = order.first();
    else if (!ws()->macros.items().isEmpty()) m.collection = ws()->macros.items().last().collection;
    append(macros(), m);
    return m.id;
}
void LiveTools::addHere()
{
    if (page == ToolSection::Timers) select(text(addTimer()));
    else if (page == ToolSection::Macros) select(addMacro());
}
void LiveTools::newText() { edit(QStringLiteral("props"), text(addProp(QStringLiteral("Text"), propArt::text(QStringLiteral("New text"), propArt::canvas(*ws()))))); }
void LiveTools::newShape(int shape)
{
    const auto s = propArt::allShapes[qBound(0, shape, 2)];
    edit(QStringLiteral("props"), text(addProp(propArt::title(s), propArt::shape(s, propArt::canvas(*ws())))));
}
void LiveTools::newPicture(const QUrl &file)
{
    const auto home = context->take(file.toLocalFile());
    if (!home) return;
    const auto s = propArt::image(*home, propArt::canvas(*ws()));
    if (!s) { context->ui()->notices()->post(QStringLiteral("This picture could not be opened.")); return; }
    edit(QStringLiteral("props"), text(addProp(QFileInfo(file.toLocalFile()).completeBaseName(), *s)));
}
QVariantList LiveTools::openSlides() const
{
    QVariantList r;
    auto *d = context->documents()->current();
    if (!d) return r;
    const auto &live = context->live()->slide();
    const QString on = live && files::same(live->document, d->path()) ? live->cueID : QString();
    const auto &seq = d->sequence();
    for (qsizetype i = 0; i < seq.size(); ++i) {
        const auto s = seq[i].cue.slide();
        r.append(QVariantMap{{"cue", seq[i].cue.id()}, {"title", QStringLiteral("%1 · %2").arg(QString::number(i + 1), seq[i].group.name())}, {"slide", s ? QVariant::fromValue(*s) : QVariant()}, {"isLive", seq[i].cue.id() == on}});
    }
    return r;
}
QString LiveTools::openName() const { const auto *d = context->documents()->current(); return d ? QFileInfo(d->path()).completeBaseName() : QString(); }
QString LiveTools::chosenSlide() const
{
    const auto *d = context->documents()->current();
    const auto &c = context->documents()->selectedCues();
    if (c.size() == 1) return *c.begin();
    const auto &live = context->live()->slide();
    return d && live && files::same(live->document, d->path()) ? live->cueID : QString();
}
void LiveTools::newFromSlide(const QString &cue, bool withBackground)
{
    auto *d = context->documents()->current();
    if (!d) return;
    for (const auto &x : d->sequence()) if (x.cue.id() == cue) if (const auto s = x.cue.slide()) { edit(QStringLiteral("props"), text(addProp(openName(), propArt::copy(*s, withBackground)))); return; }
}

// MARK: Collections

/// The user's order first, then any others as they come.
QStringList LiveTools::collections(const QStringList &used, const QStringList &order)
{
    QStringList r = order;
    for (const auto &c : used) if (!r.contains(c)) r.append(c);
    return r.isEmpty() ? QStringList{QStringLiteral("Default")} : r;
}
template<class T> static QStringList collectionsOf(const QList<T> &l) { QStringList r; for (const auto &x : l) r.append(x.collection); return r; }
QStringList LiveTools::propCollections() const { return collections(collectionsOf(ws()->props.items()), settings->config().propCollections); }
QStringList LiveTools::macroCollections() const { return collections(collectionsOf(ws()->macros.items()), settings->config().macroCollections); }
void LiveTools::setCollections(const QString &name, const QStringList &order) { settings->change(name, undo(), [p = page](LiveToolsConfig &c) -> auto & { return p == ToolSection::Props ? c.propCollections : c.macroCollections; }, order); }
/// Everything that is in one collection goes to another.
template<class T> static void empty(const EditedList<T> &list, const QString &name, const QString &from, const QString &to)
{
    list.store.edit(name, list.undo, [&](QList<T> &l) { for (auto &x : l) if (collectionOf(x) == from) setCollection(x, to); });
}
void LiveTools::renameCollection(const QString &from, const QString &to)
{
    const QString n = to.trimmed(), what = QStringLiteral("Rename collection");
    if (n.isEmpty() || n == from || page == ToolSection::Timers) return;
    QStringList order;
    for (const auto &c : collections()) { const QString x = c == from ? n : c; if (!order.contains(x)) order.append(x); }
    undo().step([&] {
        setCollections(what, order);
        with(page, [&](auto l) { empty(l, what, from, n); });
    });
}
void LiveTools::raiseCollection(const QString &name)
{
    QStringList o = collections();
    const auto i = o.indexOf(name);
    if (i <= 0) return;
    o.swapItemsAt(i, i - 1);
    setCollections(QStringLiteral("Move collection"), o);
}
QString LiveTools::neighbour(const QString &collection) const
{
    const auto all = collections();
    const auto i = all.indexOf(collection);
    return i < 0 || all.size() < 2 ? QString() : all[i > 0 ? i - 1 : 1];
}
void LiveTools::removeCollection(const QString &name)
{
    const QString n = neighbour(name), what = QStringLiteral("Remove collection");
    QStringList order = collections();
    if (n.isEmpty() || !order.removeOne(name)) return;
    undo().step([&] {
        setCollections(what, order);
        with(page, [&](auto l) { empty(l, what, name, n); });
    });
    context->postUndoable(QStringLiteral("Removed the collection “%1”.").arg(name));
}
void LiveTools::place(const QString &id, const QString &collection, const QString &before)
{
    undo().step([&] {
        with(page, [&](auto l) { l.store.editItem(keyIn(l, id), QStringLiteral("Move ") + l.noun, undo(), [&](auto &x) { setCollection(x, collection); }); });
        move(sectionName(), id, before);
    });
}

// MARK: Small things

bool LiveTools::hasSymbol(const QString &name) { return !name.isEmpty() && QFile::exists(QStringLiteral(":/amvon/symbols/") + name + QStringLiteral(".svg")); }
QStringList LiveTools::symbols()
{
    static const QStringList all = [] {
        const char *names[] = {
            "bolt", "bolt.fill", "sparkles", "star.fill", "heart.fill", "flame", "sun.max", "sunrise", "sunset", "moon", "moon.stars", "cloud", "snowflake", "leaf", "drop",
            "play.fill", "pause.fill", "stop.fill", "forward.fill", "backward.fill", "record.circle", "repeat", "shuffle", "timer", "clock", "hourglass", "bell", "calendar",
            "music.note", "music.mic", "mic", "mic.fill", "guitars", "pianokeys", "speaker.wave.2", "speaker.slash", "headphones", "waveform", "metronome",
            "person.fill", "person.2.fill", "person.3.fill", "person.wave.2", "figure.stand", "figure.2.and.child.holdinghands", "hands.clap", "hand.raised", "hand.wave",
            "tv", "display", "display.2", "rectangle.on.rectangle", "rectangle.split.2x1", "square.grid.3x3", "square.stack.3d.up", "photo", "photo.on.rectangle", "film", "video", "camera", "lightbulb", "lightbulb.slash", "theatermasks",
            "text.bubble", "text.alignleft", "textformat", "quote.opening", "book", "book.closed", "books.vertical", "newspaper", "megaphone", "envelope", "phone", "wifi", "network",
            "xmark.circle", "xmark.circle.fill", "xmark", "eraser", "trash", "eye", "eye.slash", "circle.slash", "checkmark.circle", "exclamationmark.triangle", "questionmark.circle", "info.circle",
            "house", "door.left.hand.open", "cup.and.saucer", "fork.knife", "gift", "car", "bus", "airplane", "mappin", "flag", "flag.checkered", "1.circle", "2.circle", "3.circle", "4.circle", "5.circle"};
        QStringList r;
        for (const char *n : names) if (hasSymbol(QString::fromLatin1(n))) r.append(QString::fromLatin1(n));
        return r;
    }();
    return all;
}
QString LiveTools::shortcutUser(const QVariant &shortcut, const QString &macro) const { const auto m = shortcut.toMap(); return ShortcutCenter::owner(*this, KeyShortcut(m.value("keyCode", -1).toInt(), m.value("modifiers").toUInt()), macro); }

// MARK: Shortcuts

ShortcutCenter::ShortcutCenter(LiveTools *t) : QObject(t), tools(t)
{
    connect(&t->context->workspace()->macros, &StoreBase::changed, this, [this] { build(); });
    connect(t->settings, &LiveToolsSettings::changed, this, [this] { build(); });
    build();
}
QString ShortcutCenter::owner(const LiveTools &t, const KeyShortcut &s, const QString &except)
{
    if (!s.isValid()) return {};
    const auto &keys = t.settings->config().macroShortcuts;
    for (const auto &m : t.context->workspace()->macros.items()) if (m.id != except && keys.contains(m.id) && keys.value(m.id).matches(s)) return QStringLiteral("Macro: ") + m.name;
    return t.context->ui()->use(s, QStringLiteral("live-tools"));
}
void ShortcutCenter::build()
{
    QList<UIRegistry::Item> items;
    const auto &keys = tools->settings->config().macroShortcuts;
    for (const auto &m : tools->context->workspace()->macros.items())
        if (keys.contains(m.id)) items.append({QStringLiteral("Macro: ") + m.name, keys.value(m.id), [t = tools, id = m.id] { t->runMacro(id); }});
    tools->context->ui()->setMenu(QStringLiteral("Actions"), QStringLiteral("live-tools"), items);
}

} // namespace amvon
