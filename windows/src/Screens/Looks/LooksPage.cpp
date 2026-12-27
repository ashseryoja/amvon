#include "LooksPage.h"
#include "Render/SlideRenderer.h"
#include "Screens/Setup/ScreensModel.h"
#include <QGuiApplication>
#include <QLocale>
#include <QSet>
#include <QThreadPool>
#include <QWindow>
#include <cmath>

namespace amvon::setup {

static const std::pair<const char *, OutputLayer> layerNames[] = {{"timers", OutputLayer::Timers}, {"props", OutputLayer::Props}, {"announcements", OutputLayer::Announcements}, {"slide", OutputLayer::Slide}, {"media", OutputLayer::Media}, {"videoInput", OutputLayer::VideoInput}};
static constexpr Transition::Kind transitionKinds[] = {Transition::Kind::Cut, Transition::Kind::Dissolve, Transition::Kind::FadeThroughBlack, Transition::Kind::SlideLeft, Transition::Kind::SlideRight, Transition::Kind::SlideUp, Transition::Kind::SlideDown, Transition::Kind::Zoom, Transition::Kind::Wipe};

LooksPage::LooksPage(ScreensModel *m) : model(m)
{
    auto *c = m->context;
    const auto again = [this] { refresh(); };
    connect(m->lookController, &LookController::changed, this, again);
    connect(&c->workspace()->screens, &StoreBase::changed, this, again);
    connect(&c->workspace()->masks, &StoreBase::changed, this, again);
    connect(c->live(), &LiveState::audienceEnabledChanged, this, again);
    pause.setSingleShot(true);
    connect(&pause, &QTimer::timeout, this, &LooksPage::checkNow);
    connect(c->documents(), &DocumentStore::currentChanged, this, [this] { follow(); checkSoon(0); });
    connect(this, &LooksPage::activeChanged, this, [this] { if (isActive) { readThemes(); asked.clear(); checkSoon(0); } });
    // Themes may have been changed in another window in the meantime.
    if (auto *app = qobject_cast<QGuiApplication *>(QCoreApplication::instance())) connect(app, &QGuiApplication::focusWindowChanged, this, [this](QWindow *w) { if (w && isActive) { readThemes(); asked.clear(); checkSoon(0); } });
    addMenus();
    follow();
    refresh();
}

QList<ScreenSpec> LooksPage::audience() const { QList<ScreenSpec> l; for (const auto &s : model->context->workspace()->screens.items()) if (!s.isStage) l.append(s); return l; }
bool LooksPage::isLive() const { return saved.isNull() || !model->context->workspace()->looks.find(saved); }
LookSpec LooksPage::chosen() const { const auto *l = saved.isNull() ? nullptr : model->context->workspace()->looks.find(saved); return l ? *l : model->lookController->current(); }

void LooksPage::refresh()
{
    const auto *looks = model->lookController;
    const auto now = looks->current(), l = chosen();
    const bool onAir = isLive(), edited = looks->isEdited();
    QList<Rows::Row> rows, columns;
    for (const auto &x : looks->presets()) { const auto id = text(x.id); rows.append({id, {{"id", id}, {"name", x.name}, {"selected", !onAir && x.id == saved}, {"live", x.id == now.id}}}); }
    presetRows.set(rows);
    for (const auto &s : audience()) {
        const auto x = l.screen(s.id);
        const auto *mask = x.mask ? model->context->workspace()->masks.find(*x.mask) : nullptr;
        QVariantMap m{{"id", text(s.id)}, {"name", s.name}, {"aspect", s.size.width / qMax(s.size.height, 1.0)}, {"mask", !x.mask ? QStringLiteral("None") : mask ? mask->name : QStringLiteral("Missing")}, {"theme", themeTitle(x.theme)}};
        for (const auto &[name, layer] : layerNames) m.insert(QLatin1String(name), x.layers.contains(layer));
        columns.append({text(s.id), m});
    }
    columnRows.set(columns);
    liveMap = {{"name", now.name}, {"edited", edited}, {"onAir", model->context->live()->audienceEnabled()}};
    lookMap = {{"id", text(l.id)}, {"name", l.name}, {"isLive", onAir}, {"edited", onAir && edited}, {"canUndo", onAir && edited && looks->preset().has_value()}, {"canDelete", looks->presets().size() > 1},
               {"isCut", l.transition.kind == Transition::Kind::Cut}, {"transitionTitle", title(l.transition.kind)}, {"seconds", l.transition.duration}};
    picture = onAir ? QVariant() : QVariant::fromValue(l);
    emit changed();
    checkSoon(0);
}

// MARK: Changing

void LooksPage::edit(const std::function<void(LookSpec &)> &change) { if (isLive()) model->lookController->editLive(change); else model->lookController->edit(saved, change); }
void LooksPage::editScreen(const QString &screen, const std::function<void(LookSpec::Screen &)> &change) { const QUuid id(screen); edit([&](LookSpec &l) { auto x = l.screen(id); change(x); l.screens.insert(id, x); }); }
void LooksPage::choose(const QString &id) { saved = QUuid(id); refresh(); }
void LooksPage::rename(const QString &name) { model->lookController->rename(chosen().id, name); }
void LooksPage::create() { saved = model->lookController->create(); refresh(); }
void LooksPage::remove(const QString &id) { model->lookController->remove(QUuid(id)); saved = {}; refresh(); }
void LooksPage::makeLive() { const auto id = chosen().id; saved = {}; model->lookController->use(id); refresh(); }
void LooksPage::save() { model->lookController->saveLive(); }
void LooksPage::saveAs(const QString &name) { model->lookController->saveLiveAs(name); saved = {}; refresh(); }
void LooksPage::undo() { model->lookController->revert(); }
void LooksPage::toggle(const QString &screen, const QString &layer)
{
    for (const auto &[name, l] : layerNames)
        if (layer == QLatin1String(name)) editScreen(screen, [l = l](LookSpec::Screen &x) { if (x.layers.contains(l)) x.layers.remove(l); else x.layers.insert(l); });
}
void LooksPage::setSeconds(double s) { const double v = std::round(qBound(0.0, s, 10.0) * 10) / 10; edit([&](LookSpec &l) { l.transition.duration = v; }); }

// MARK: Themes

void LooksPage::readThemes()
{
    QList<Theme> l;
    const auto *ws = model->context->workspace();
    for (const auto &n : ws->themeNames()) {
        const auto t = ws->theme(n);
        if (!t) continue;
        Theme x{n, {}};
        for (const auto &s : t->slides) x.slides.append({s.id(), s.name().isEmpty() ? QStringLiteral("Slide %1").arg(x.slides.size() + 1) : s.name()});
        l.append(x);
    }
    themes = l;
    refresh();
}
QString LooksPage::themeTitle(const std::optional<ThemeReference> &t) const
{
    if (!t) return QStringLiteral("As in the song");
    for (const auto &x : themes) {
        if (x.name != t->theme) continue;
        for (const auto &[id, name] : x.slides) if (sameID(id, t->slideID)) return QStringLiteral("%1 · %2").arg(x.name, name);
        return QStringLiteral("%1 · missing slide").arg(x.name);
    }
    return themes.isEmpty() ? t->theme : QStringLiteral("%1 (missing)").arg(t->theme);
}

// MARK: Advice

void LooksPage::follow()
{
    disconnect(document);
    if (auto *d = model->context->documents()->current()) document = connect(d, &PresentationDocument::contentChanged, this, [this] { asked.clear(); checkSoon(500); });
}
void LooksPage::checkSoon(int wait) { if (isActive && (wait > 0 || !pause.isActive())) pause.start(wait); }
void LooksPage::checkNow()
{
    const auto l = chosen();
    const auto *ws = model->context->workspace();
    const auto *doc = model->context->documents()->current();
    QStringList about{doc ? doc->path() : QString()};
    QList<Result> work;
    for (const auto &s : audience()) {
        const auto t = l.screen(s.id).theme;
        about.append(text(s.id) + s.name + (t ? t->theme + u'\n' + t->slideID : QString()));
        if (t) work.append({s.id, s.name, *t, std::nullopt, {}, {}});
    }
    if (about == asked) return;
    asked = about;
    for (auto &w : work) w.theme = ws->themeSlide(w.ref);
    song = doc ? doc->content().name() : QString();
    const auto slides = doc ? doc->sequence() : QList<ProPresentation::Step>();
    QPointer<LooksPage> me(this);
    QThreadPool::globalInstance()->start([me, work, slides, n = ++generation]() mutable {
        for (auto &w : work) if (w.theme) { w.outside = themefit::outside(*w.theme); w.overflows = themefit::overflows(*w.theme, slides); }
        QMetaObject::invokeMethod(qApp, [me, work, n] { if (me && me->generation == n) me->show(work); });
    });
}
static QString listed(const QStringList &l) { return l.size() < 2 ? l.value(0) : l.size() == 2 ? l[0] + QStringLiteral(" and ") + l[1] : QStringList(l.mid(0, l.size() - 1)).join(QStringLiteral(", ")) + QStringLiteral(", and ") + l.last(); }
void LooksPage::show(const QList<Result> &found)
{
    results = found;
    QList<Rows::Row> rows;
    const auto add = [&](const Result &r, const char *kind, const QString &words, const char *symbol, const char *tone, bool cut) {
        rows.append({text(r.screen) + QLatin1String(kind), {{"text", words}, {"symbol", symbol}, {"tone", tone}, {"screen", text(r.screen)}, {"canShow", cut}, {"canShrink", cut}}});
    };
    for (const auto &r : found) {
        if (!r.theme) add(r, "missing", QStringLiteral("The theme “%1” for %2 was not found. Songs show their own style.").arg(r.ref.theme, r.name), "exclamationmark.triangle", "warn", false);
        else if (!r.overflows.isEmpty()) {
            QSet<QString> cues;
            for (const auto &o : r.overflows) cues.insert(o.cue);
            add(r, "cut", QStringLiteral("%1 slide%2 will be cut off on %3: the text is taller than its box in the theme.").arg(cues.size()).arg(cues.size() == 1 ? QString() : QStringLiteral("s"), r.name), "exclamationmark.triangle", "warn", true);
        } else if (!song.isEmpty()) add(r, "fits", QStringLiteral("Every slide fits on %1.").arg(r.name), "checkmark.circle", "good", false);
        QStringList gone, partly, words;
        for (const auto &o : r.outside) (o.hidden > 0.98 ? gone : partly).append(u'“' + o.name + u'”');
        if (!gone.isEmpty()) words.append(QStringLiteral("%1 %2 outside the screen, so nobody sees %3 on %4.").arg(listed(gone), gone.size() == 1 ? QStringLiteral("is") : QStringLiteral("are"), gone.size() == 1 ? QStringLiteral("it") : QStringLiteral("them"), r.name));
        if (!partly.isEmpty()) words.append(QStringLiteral("%1 %2 out of the screen on %3.").arg(listed(partly), partly.size() == 1 ? QStringLiteral("sticks") : QStringLiteral("stick"), r.name));
        if (!words.isEmpty()) add(r, "outside", words.join(u' '), "eye.slash", "quiet", false);
    }
    checkRows.set(rows);
    emit checked();
}
QVariantList LooksPage::overflows(const QString &screen) const
{
    QVariantList l;
    const auto *doc = model->context->documents()->current();
    for (const auto &r : results) {
        if (r.screen != QUuid(screen) || !r.theme) continue;
        for (const auto &o : r.overflows) {
            const auto *cue = doc ? doc->content().cue(o.cue) : nullptr;
            const auto slide = cue ? cue->slide() : std::nullopt;
            l.append(QVariantMap{{"slide", slide ? QVariant::fromValue(theming::apply(r.theme, *slide)) : QVariant()}, {"title", QStringLiteral("%1 · %2").arg(o.position).arg(o.group)}, {"words", o.words},
                                 {"detail", QStringLiteral("Text %1 % of the height of “%2”").arg(qRound(o.excess * 100)).arg(o.box)}});
        }
    }
    return l;
}
void LooksPage::shrink(const QString &screen)
{
    for (const auto &r : std::as_const(results)) {
        if (r.screen != QUuid(screen)) continue;
        if (const auto e = themefit::turnOnShrinking(r.ref, *model->context->workspace()); !e.isEmpty()) emit failed(QStringLiteral("The theme was not changed"), e);
        asked.clear();
        checkSoon(0);
        return;
    }
}

// MARK: Menus

void LooksPage::addMenus()
{
    using E = MenuEntry;
    auto &m = model->menus;
    auto *looks = model->lookController;
    m.add(QStringLiteral("look"), [this, looks](const QString &id) {
        const QUuid look(id);
        const auto &l = looks->presets();
        const auto i = model->context->workspace()->looks.indexOf(look);
        if (i < 0) return QList<E>();
        return QList<E>{E::item(QStringLiteral("Make live"), [looks, look] { looks->use(look); }), E::item(QStringLiteral("Duplicate"), [this, looks, look] { if (const auto n = looks->duplicate(look)) choose(text(*n)); }),
                        E::item(QStringLiteral("Move up"), [looks, look] { looks->move(look, -1); }, i > 0), E::item(QStringLiteral("Move down"), [looks, look] { looks->move(look, 1); }, i + 1 < l.size()), E::line(),
                        E::danger(QStringLiteral("Delete…"), [this, id, name = l[i].name] { emit askDelete(id, name); }, l.size() > 1)};
    });
    m.add(QStringLiteral("lookMore"), [this, looks](const QString &) {
        if (isLive()) return QList<E>{E::item(QStringLiteral("Save as a new Look…"), [this, looks] { emit askName(looks->current().name + QStringLiteral(" 2")); })};
        const auto l = chosen();
        return QList<E>{E::item(QStringLiteral("Duplicate"), [this, looks, id = l.id] { if (const auto n = looks->duplicate(id)) choose(text(*n)); }), E::line(),
                        E::danger(QStringLiteral("Delete…"), [this, l] { emit askDelete(text(l.id), l.name); }, looks->presets().size() > 1)};
    });
    m.add(QStringLiteral("lookTransition"), [this](const QString &) {
        QList<E> l;
        const auto now = chosen().transition.kind;
        for (const auto k : transitionKinds) l.append(E::tick(title(k), k == now, [this, k] { edit([k](LookSpec &x) { x.transition.kind = k; }); }));
        return l;
    });
    m.add(QStringLiteral("lookMask"), [this](const QString &screen) {
        const auto now = chosen().screen(QUuid(screen)).mask;
        const auto put = [this, screen](std::optional<QUuid> id) { editScreen(screen, [id](LookSpec::Screen &x) { x.mask = id; }); };
        QList<E> l{E::tick(QStringLiteral("None"), !now, [put] { put(std::nullopt); }), E::line()};
        for (const auto &x : model->context->workspace()->masks.items()) l.append(E::tick(x.name, now == x.id, [put, id = x.id] { put(id); }));
        if (!model->context->workspace()->masks.items().isEmpty()) l.append(E::line());
        return l + QList<E>{E::item(QStringLiteral("Edit masks…"), [this, now] { if (now) model->mask = *now; model->setSection(QStringLiteral("masks")); })};
    });
    m.add(QStringLiteral("lookTheme"), [this](const QString &screen) {
        readThemes();
        const auto now = chosen().screen(QUuid(screen)).theme;
        const auto put = [this, screen](std::optional<ThemeReference> t) { editScreen(screen, [t](LookSpec::Screen &x) { x.theme = t; }); };
        QList<E> l{E::tick(QStringLiteral("As in the song"), !now, [put] { put(std::nullopt); }), E::line()};
        for (const auto &t : std::as_const(themes)) {
            QList<E> slides;
            for (const auto &[id, name] : t.slides) slides.append(E::tick(name, now && now->theme == t.name && sameID(now->slideID, id), [put, r = ThemeReference{t.name, id}] { put(r); }));
            l.append(E::menu(t.name, slides));
        }
        if (themes.isEmpty()) l.append(E::item(QStringLiteral("No themes yet. Make one in the theme editor."), {}, false));
        return l;
    });
    // The Look on air, one click away in the bar.
    m.add(QStringLiteral("looks"), [this, looks](const QString &) {
        QList<E> l;
        const auto now = looks->current();
        for (const auto &x : looks->presets()) l.append(E::tick(x.name, x.id == now.id, [looks, id = x.id] { looks->use(id); }));
        if (looks->isEdited()) l += {E::line(), E::item(QStringLiteral("Save changes to “%1”").arg(now.name), [looks] { looks->saveLive(); }), E::item(QStringLiteral("Undo changes"), [looks] { looks->revert(); })};
        return l + QList<E>{E::line(), E::item(QStringLiteral("Edit Looks…"), [this] { model->open(QStringLiteral("looks")); })};
    });
}

} // namespace amvon::setup
