#include "LookController.h"
#include <QPointer>

namespace amvon {

static QPointer<LookController> theOne;
LookController *LookController::instance() { return theOne; }

LookController::LookController(AppContext *c, Store<ScreensPreferences> *p, QObject *parent) : QObject(parent), context(c), preferences(p)
{
    theOne = this;
    // Come back the way the last show ended.
    auto *live = c->live();
    if (!p->items().isEmpty()) {
        const auto saved = p->items().first();
        if (saved.editedLook && saved.lookID == saved.editedLook->id) { live->setLook(saved.editedLook->id); live->setEditedLook(saved.editedLook); }
        else if (saved.lookID && c->workspace()->looks.find(*saved.lookID)) live->setLook(*saved.lookID);
    }
    // The Look and its changes are set one after the other: wait until both are there.
    const auto later = [this] {
        if (waiting) return;
        waiting = true;
        QMetaObject::invokeMethod(this, [this] { waiting = false; remember(); emit changed(); }, Qt::QueuedConnection);
    };
    connect(live, &LiveState::lookChanged, this, later);
    connect(&c->workspace()->looks, &StoreBase::changed, this, later);
    // Applying a Look always means its saved state, also when it is the one on air with changes.
    QPointer<LookController> me(this);
    c->commands()->add([me](const Command &x) { return x.kind == Command::Kind::Look && me && me->apply(x.id); });
}
LookController::~LookController() = default;

const QList<LookSpec> &LookController::presets() const { return context->workspace()->looks.items(); }
std::optional<LookSpec> LookController::preset() const { const auto *l = context->workspace()->looks.find(context->live()->look()); return l ? std::optional(*l) : std::nullopt; }
bool LookController::isEdited() const { const auto &e = context->live()->editedLook(); return e && e->id == context->live()->look() && e != preset(); }
void LookController::remember()
{
    auto p = preferences->items().isEmpty() ? ScreensPreferences() : preferences->items().first();
    const auto id = context->live()->look();
    const auto &e = context->live()->editedLook();
    p.lookID = id.isNull() ? std::nullopt : std::optional(id);
    p.editedLook = e && e->id == id ? e : std::nullopt;
    preferences->set({p});
}

bool LookController::apply(const QUuid &id)
{
    if (!context->workspace()->looks.find(id)) return false;
    context->live()->setEditedLook(std::nullopt);
    context->live()->setLook(id);
    return true;
}
void LookController::editLive(const Change &change)
{
    auto l = current();
    context->live()->setLook(l.id);
    change(l);
    context->live()->setEditedLook(l == preset() ? std::nullopt : std::optional(l));
}
void LookController::revert() { context->live()->setEditedLook(std::nullopt); }
void LookController::saveLive()
{
    const auto l = current();
    context->workspace()->looks.edit([&](QList<LookSpec> &all) { for (auto &x : all) if (x.id == l.id) { x = l; return; } all.append(l); });
    revert();
}
QUuid LookController::saveLiveAs(const QString &name)
{
    auto l = current();
    l.id = QUuid::createUuid(); l.name = free(name.trimmed());
    context->workspace()->looks.edit([&](QList<LookSpec> &all) { all.append(l); });
    apply(l.id);
    return l.id;
}

void LookController::edit(const QUuid &id, const Change &change)
{
    const auto *old = context->workspace()->looks.find(id);
    if (!old) return;
    auto l = *old;
    change(l);
    if (l == *old) return;
    keepLive(id);
    context->workspace()->looks.editItem(id, [&](LookSpec &x) { x = l; });
}
void LookController::rename(const QUuid &id, const QString &name)
{
    const QString n = name.trimmed();
    if (n.isEmpty() || !context->workspace()->looks.find(id)) return;
    if (auto e = context->live()->editedLook(); e && e->id == id) { e->name = n; context->live()->setEditedLook(e); }
    context->workspace()->looks.editItem(id, [&](LookSpec &x) { x.name = n; });
}
QUuid LookController::create()
{
    LookSpec l;
    l.name = free(QStringLiteral("New Look"));
    context->workspace()->looks.edit([&](QList<LookSpec> &all) { all.append(l); });
    return l.id;
}
std::optional<QUuid> LookController::duplicate(const QUuid &id)
{
    const auto i = context->workspace()->looks.indexOf(id);
    if (i < 0) return std::nullopt;
    auto l = presets()[i];
    l.id = QUuid::createUuid(); l.name = free(l.name + QStringLiteral(" copy"));
    context->workspace()->looks.edit([&](QList<LookSpec> &all) { all.insert(i + 1, l); });
    return l.id;
}
void LookController::remove(const QUuid &id)
{
    if (presets().size() < 2) return;
    keepLive(id);
    context->workspace()->looks.edit([&](QList<LookSpec> &all) { all.removeIf([&](const LookSpec &l) { return l.id == id; }); });
}
void LookController::move(const QUuid &id, int by)
{
    const auto i = context->workspace()->looks.indexOf(id);
    if (i >= 0 && i + by >= 0 && i + by < presets().size()) context->workspace()->looks.edit([&](QList<LookSpec> &all) { all.swapItemsAt(i, i + by); });
}
void LookController::use(const QUuid &id) { context->commands()->run(Command::look(id)); }

/// Before a saved Look changes under the screens, they keep a copy of how it was.
void LookController::keepLive(const QUuid &id)
{
    auto *live = context->live();
    const bool shown = live->look() == id || (live->look().isNull() && current().id == id);
    if (!shown || (live->editedLook() && live->editedLook()->id == id)) return;
    const auto l = current();
    live->setLook(l.id);
    live->setEditedLook(l);
}
QString LookController::free(const QString &name) const
{
    const QString base = name.isEmpty() ? QStringLiteral("New Look") : name;
    QString n = base;
    for (int i = 2; std::any_of(presets().begin(), presets().end(), [&](const LookSpec &l) { return l.name == n; }); ++i) n = QStringLiteral("%1 %2").arg(base).arg(i);
    return n;
}

} // namespace amvon
