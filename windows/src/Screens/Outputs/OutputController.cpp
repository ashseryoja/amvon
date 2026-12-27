#include "OutputController.h"
#include "Core/System.h"
#include "OutputWindow.h"
#include "SystemDisplays.h"
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPointer>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QScreen>
#include <QTimer>
#if __has_include("Screens/NDI/NDILibrary.h")
#include "Screens/NDI/NDILibrary.h"
#endif

namespace amvon {

using Kind = OutputPlan::Place::Kind;
using ProblemKind = OutputPlan::Problem::Kind;

static QPointer<OutputController> theOne;
OutputController *OutputController::instance() { return theOne; }
Store<ScreensPreferences> *OutputController::preferences()
{
    static QPointer<Store<ScreensPreferences>> store;
    auto *ws = AppContext::instance()->workspace();
    if (!store || store->parent() != ws) store = new Store<ScreensPreferences>(ws->settingsPath(QStringLiteral("screens-preferences")), {ScreensPreferences()}, ws);
    return store;
}
static bool canSend()
{
#if __has_include("Screens/NDI/NDILibrary.h")
    return NDILibrary::isInstalled();
#else
    return false;
#endif
}

OutputController::OutputController(AppContext *c, Displays *d, QObject *parent, std::unique_ptr<OutputPresenter> p) : QObject(parent), context(c), source(d), presenter(std::move(p))
{
    theOne = this;
    occupied = [this] { return operatorDisplays(); };
    ask = [this](const DisplayInfo &d, std::function<void(CoverAnswer)> done) { askInFront(d, std::move(done)); };
    if (source) connect(source, &Displays::changed, this, &OutputController::apply);
    connect(&c->workspace()->screens, &StoreBase::changed, this, [this] { schedule(); });
    connect(c->live(), &LiveState::audienceEnabledChanged, this, [this] { switched(context->live()->audienceEnabled()); });
    connect(c->live(), &LiveState::stageEnabledChanged, this, [this] { switched(context->live()->stageEnabled()); });
    apply();
}
OutputController::~OutputController() { finish(); }
void OutputController::schedule()
{
    if (isScheduled) return;
    isScheduled = true;
    QMetaObject::invokeMethod(this, [this] { if (isScheduled) apply(); }, Qt::QueuedConnection);
}
/// A yes to covering a display counts until the outputs go off.
void OutputController::switched(bool on)
{
    if (!on) { allowed.clear(); declined.clear(); dismissed.clear(); }
    schedule();
}

void OutputController::apply()
{
    isScheduled = false;
    if (isApplying) { schedule(); return; }
    isApplying = true;
    auto *live = context->live();
    const auto d = source ? source->displays() : QList<DisplayInfo>();
    if (d != found) { found = d; if (identifying && presenter) presenter->label(found); emit displaysChanged(); }
    const bool ndi = canSend();
    const auto busy = occupied ? occupied() : QSet<quint32>();
    const auto &screens = context->workspace()->screens.items();
    const auto plan = OutputPlan::make(screens, found, live->audienceEnabled(), live->stageEnabled(), busy, allowed, ndi);
    QList<OutputPlan::Item> wanted;
    if (presenter) for (const auto &i : plan.items) if (!dismissed.contains(i.key)) wanted.append(i);
    for (auto i = windows.begin(); i != windows.end();) {
        const bool stays = std::any_of(wanted.begin(), wanted.end(), [&](const auto &w) { return w.key == i->first && w.place.kind == i->second.kind; });
        if (stays) { ++i; continue; }
        const auto key = i->first;
        i = windows.erase(i);
        if (states.remove(key)) emit signalStatesChanged();
    }
    for (const auto &i : std::as_const(wanted)) {
        if (const auto w = windows.find(i.key); w != windows.end()) w->second.output->update(i);
        else {
            OutputEvents e;
            const auto key = i.key;
            // The window tells it while it is still on the way; what follows may take it away.
            e.closed = [this, key] { QMetaObject::invokeMethod(this, [this, key] { userClosed(key); }, Qt::QueuedConnection); };
            e.key = [this](const QKeyEvent &k) { return handle(k); };
            e.state = [this, key](const SignalState &s) { if (!windows.contains(key) || (states.contains(key) && states[key] == s)) return; states[key] = s; emit signalStatesChanged(); };
            if (i.place.kind == Kind::NDI) { states[key] = {}; emit signalStatesChanged(); }
            windows[key] = {presenter->present(i, i.place.kind == Kind::Display && busy.contains(i.place.display.id), e), i.place.kind};
        }
        if (const auto w = windows.find(i.key); w != windows.end() && w->second.output) w->second.output->show(pattern(i.key.screen));
    }
    if (plan != now) { now = plan; emit planChanged(); }
    if (const auto c = OutputPlan::make(screens, found, true, true, busy, allowed, ndi); c != all) { all = c; emit checkChanged(); }

    // A red switch in the toolbar means people see something. Without any output that would be untrue. A display that was unplugged is waited for.
    bool leadsToSetup = false;
    if (presenter) for (const bool isStage : {false, true}) {
        if (!(isStage ? live->stageEnabled() : live->audienceEnabled())) continue;
        const auto own = [&](const OutputPlan::Key &k) { const auto *s = context->workspace()->screens.find(k.screen); return s && s->isStage == isStage; };
        bool waits = false, wasDeclined = false;
        for (const auto &p : plan.problems) {
            if (!own(p.key)) continue;
            if (p.kind == ProblemKind::Disconnected) waits = true;
            if (p.kind == ProblemKind::CoversOperator) { wasDeclined = true; if (!declined.contains(p.display)) waits = true; }
        }
        if (waits || std::any_of(plan.items.begin(), plan.items.end(), [&](const auto &i) { return i.isStage == isStage; })) continue;
        if (isStage) live->setStageEnabled(false); else live->setAudienceEnabled(false);
        if (!wasDeclined) leadsToSetup = true;
    }
    // Pictures stay on while outputs do, and timers stay exact although the operator's window may be covered.
    const bool on = presenter && (live->audienceEnabled() || live->stageEnabled());
    if (on && !awake) { native::keepAwake(true); awake = std::shared_ptr<void>(this, [exact = keepTimersExact("Outputs are on")](void *) { native::keepAwake(false); }); }
    if (!on) awake.reset();
    isApplying = false;
    if (leadsToSetup && needsSetup) needsSetup();
    if (presenter) { const auto problems = plan.problems; for (const auto &p : problems) if (p.kind == ProblemKind::CoversOperator) for (const auto &x : std::as_const(found)) if (x.id == p.display) { confirmCovering(x); break; } }
}

void OutputController::confirmCovering(const DisplayInfo &d)
{
    if (asking.contains(d.id) || declined.contains(d.id) || !ask) return;
    asking.insert(d.id);
    ask(d, [me = QPointer(this), id = d.id](CoverAnswer a) {
        if (!me) return;
        me->asking.remove(id);
        switch (a) {
        case CoverAnswer::Cover: me->allowed.insert(id); break;
        case CoverAnswer::KeepFree: me->declined.insert(id); break;
        case CoverAnswer::Window: {
            const auto *live = me->context->live();
            auto l = me->context->workspace()->screens.items();
            for (auto &s : l) if (s.isStage ? live->stageEnabled() : live->audienceEnabled()) for (auto &t : s.outputs) if (const auto o = displayOf(t, me->found); o && o->id == id) t.kind = {OutputTarget::Kind::Type::Window};
            me->context->workspace()->screens.set(l);
        }
        }
        me->apply();
    });
}
void OutputController::askAgain(quint32 d) { declined.remove(d); apply(); }
void OutputController::userClosed(const OutputPlan::Key &k)
{
    windows.erase(k);
    dismissed.insert(k);
    // The last window of its kind was closed: the switch in the toolbar must not claim otherwise.
    const auto *s = context->workspace()->screens.find(k.screen);
    const bool isStage = s && s->isStage;
    if (std::any_of(now.items.begin(), now.items.end(), [&](const auto &i) { return i.isStage == isStage && windows.contains(i.key); })) return;
    if (isStage) context->live()->setStageEnabled(false); else context->live()->setAudienceEnabled(false);
}
/// The emergency exit: closes every output at once, without waiting for anything.
void OutputController::turnEverythingOff()
{
    windows.clear();
    if (!states.isEmpty()) { states.clear(); emit signalStatesChanged(); }
    context->live()->setAudienceEnabled(false); context->live()->setStageEnabled(false);
    apply();
}
void OutputController::finish() { windows.clear(); if (presenter) presenter->label({}); presenter.reset(); awake.reset(); }
bool OutputController::handle(const QKeyEvent &e)
{
    if (e.key() == Qt::Key_Escape) { turnEverythingOff(); return true; }
    const auto &p = preferences()->items();
    if (!p.isEmpty() && !p.first().controlsSlidesFromOutputs) return false;
    if (e.modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) return false;
    switch (e.key()) {
    case Qt::Key_Space: case Qt::Key_Right: case Qt::Key_Down: case Qt::Key_PageDown: context->commands()->run(Command::nextSlide()); return true;
    case Qt::Key_Left: case Qt::Key_Up: case Qt::Key_PageUp: context->commands()->run(Command::previousSlide()); return true;
    default: return false;
    }
}

// MARK: Setup aids
void OutputController::setPattern(std::optional<TestPattern> p, const QUuid &screen)
{
    if (pattern(screen) == p) return;
    if (p) patterns.insert(screen, *p); else patterns.remove(screen);
    for (auto &[k, w] : windows) if (k.screen == screen && w.output) w.output->show(p);
    emit patternsChanged();
}
void OutputController::keepIdentifying(bool on)
{
    if (on == identifying) return;
    identifying = on; ++labelled;
    if (presenter) presenter->label(on ? found : QList<DisplayInfo>());
    emit identifyingChanged();
}
void OutputController::identify()
{
    if (identifying || !presenter) return;
    presenter->label(found);
    QTimer::singleShot(3000, this, [this, mine = ++labelled] { if (mine == labelled) presenter->label({}); });
}

// MARK: Asking
static QList<QQuickWindow *> operatorWindows()
{
    QList<QQuickWindow *> l;
    for (auto *w : QGuiApplication::topLevelWindows())
        if (auto *q = qobject_cast<QQuickWindow *>(w); q && !dynamic_cast<OutputWindow *>(w) && w->isVisible() && !(w->windowStates() & Qt::WindowMinimized) && (w->flags() & Qt::WindowType_Mask) == Qt::Window) l.append(q);
    return l;
}
QSet<quint32> OutputController::operatorDisplays() const
{
    QSet<quint32> l;
    for (const auto *w : operatorWindows()) if (const auto *s = w->screen()) for (const auto &d : found) if (d.frame.toRect() == s->geometry()) l.insert(d.id);
    return l;
}
void OutputController::askInFront(const DisplayInfo &d, std::function<void(CoverAnswer)> done)
{
    const auto windows = operatorWindows();
    auto *engine = qobject_cast<QQmlEngine *>(context->property("engine").value<QObject *>());
    auto *front = qobject_cast<QQuickWindow *>(QGuiApplication::focusWindow());
    if (!windows.contains(front)) front = windows.value(0);
    if (!engine || !front) { done(CoverAnswer::KeepFree); return; }
    QQmlComponent c(engine, QUrl(QStringLiteral("qrc:/qt/qml/Amvon/Screens/CoverQuestion.qml")));
    auto *q = qobject_cast<QQuickItem *>(c.createWithInitialProperties({{"display", d.name}, {"parent", QVariant::fromValue(front->contentItem())}}));
    if (!q) { for (const auto &e : c.errors()) qWarning().noquote() << e.toString(); done(CoverAnswer::KeepFree); return; }
    q->setParent(front);
    /// Hears the signal of the question, which only QML knows.
    auto *ear = new CoverAnswerEar(q);
    ear->done = [q, done = std::move(done)](const QString &a) { q->deleteLater(); done(a == QStringLiteral("cover") ? CoverAnswer::Cover : a == QStringLiteral("window") ? CoverAnswer::Window : CoverAnswer::KeepFree); };
    connect(q, SIGNAL(answered(QString)), ear, SLOT(hear(QString)));
}

} // namespace amvon
