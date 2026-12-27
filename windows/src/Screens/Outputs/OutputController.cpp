#include "OutputController.h"
#include <QPointer>

namespace amvon {

static QPointer<OutputController> theOne;
OutputController *OutputController::instance() { return theOne; }
Store<ScreensPreferences> *OutputController::preferences()
{
    static QPointer<Store<ScreensPreferences>> store;
    auto *ws = AppContext::instance()->workspace();
    if (!store || store->parent() != ws) store = new Store<ScreensPreferences>(ws->settingsPath(QStringLiteral("screens-preferences")), {ScreensPreferences()}, ws);
    return store;
}

OutputController::OutputController(AppContext *c, Displays *d, QObject *parent) : QObject(parent), context(c), source(d)
{
    theOne = this;
    if (source) connect(source, &Displays::changed, this, &OutputController::apply);
    connect(&c->workspace()->screens, &StoreBase::changed, this, &OutputController::apply);
    apply();
}
OutputController::~OutputController() = default;
void OutputController::apply()
{
    const auto d = source ? source->displays() : QList<DisplayInfo>();
    if (d != found) { found = d; emit displaysChanged(); }
    const auto c = OutputPlan::make(context->workspace()->screens.items(), found, true, true);
    if (c != all) { all = c; emit checkChanged(); }
}
void OutputController::askAgain(quint32) { apply(); }
void OutputController::turnEverythingOff() { context->live()->setAudienceEnabled(false); context->live()->setStageEnabled(false); }
void OutputController::setPattern(std::optional<TestPattern> p, const QUuid &screen)
{
    if (pattern(screen) == p) return;
    if (p) patterns.insert(screen, *p); else patterns.remove(screen);
    emit patternsChanged();
}
void OutputController::keepIdentifying(bool on) { if (on == identifying) return; identifying = on; emit identifyingChanged(); }
void OutputController::identify() {}

} // namespace amvon
