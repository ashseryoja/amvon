#include "LookController.h"
#include <QPointer>

namespace amvon {

static QPointer<LookController> theOne;
LookController *LookController::instance() { return theOne; }

LookController::LookController(AppContext *c, Store<ScreensPreferences> *p, QObject *parent) : QObject(parent), list(c->workspace()->looks, QStringLiteral("Look"), undo, true), context(c), preferences(p)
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
/// A change of what is on air. Once another Look went on air, taking the change back must not bring the old one back to the screens.
void LookController::put(const OnAir &next, const QString &name, const QString &what)
{
    const auto old = onAir();
    QPointer<LookController> me(this);
    undo.change<OnAir>(name, what, old, next, [me, old, next](const OnAir &v) {
        if (!me || (me->onAir().id != old.id && me->onAir().id != next.id)) return;
        auto *live = me->context->live();
        live->setLook(v.id);
        live->setEditedLook(v.edited);
    });
}
void LookController::editLive(const Change &change, const QString &what)
{
    auto l = current();
    change(l);
    const auto *saved = list.find(l.id);
    const OnAir next{l.id, saved && l == *saved ? std::nullopt : std::optional(l)};
    const auto run = [&] { put(next, QStringLiteral("Change Look"), what); };
    if (what.isEmpty()) undo.step(run); else run();
}
void LookController::revert() { undo.step([&] { put({context->live()->look(), std::nullopt}, QStringLiteral("Go back to the saved Look")); }); }
void LookController::saveLive()
{
    const auto l = current();
    undo.step([&] {
        list.store.edit(QStringLiteral("Save Look"), undo, [&](QList<LookSpec> &all) { for (auto &x : all) if (x.id == l.id) { x = l; return; } all.append(l); });
        put({context->live()->look(), std::nullopt}, QStringLiteral("Save Look"));
    });
}
QUuid LookController::saveLiveAs(const QString &name)
{
    auto l = current();
    l.id = QUuid::createUuid();
    l.name = name.trimmed().isEmpty() ? QStringLiteral("New Look") : name.trimmed();
    undo.step([&] { list.add(l); put({l.id, std::nullopt}, QStringLiteral("Save Look")); });
    return l.id;
}

void LookController::edit(const QUuid &id, const Change &change, const QString &what)
{
    const auto *old = list.find(id);
    if (!old) return;
    auto l = *old;
    change(l);
    if (l == *old) return;
    const auto run = [&] { list.change(id, [&](LookSpec &x) { x = l; }, what); };
    if (needsKeeping(id)) undo.step([&] { keepLive(id); run(); }); else run();
}
void LookController::rename(const QUuid &id, const QString &name)
{
    undo.step([&] {
        list.rename(id, name);
        const auto *l = list.find(id);
        if (auto now = onAir(); l && now.edited && now.edited->id == id) { now.edited->name = l->name; put(now, QStringLiteral("Rename Look")); }
    });
}
QUuid LookController::create()
{
    LookSpec l;
    l.name = QStringLiteral("New Look");
    return list.add(l);
}
std::optional<QUuid> LookController::duplicate(const QUuid &id) { return list.duplicate(id); }
void LookController::remove(const QUuid &id)
{
    if (list.canDelete()) undo.step([&] { keepLive(id); list.remove(id); });
}
void LookController::changeAll(const QString &name, const Change &change)
{
    undo.step([&] {
        list.store.edit(name, undo, [&](QList<LookSpec> &all) { for (auto &l : all) change(l); });
        if (auto now = onAir(); now.edited) { change(*now.edited); put(now, name); }
    });
}
void LookController::use(const QUuid &id) { context->commands()->run(Command::look(id)); }

bool LookController::needsKeeping(const QUuid &id) const
{
    const auto now = onAir();
    return (now.id == id || (now.id.isNull() && current().id == id)) && !(now.edited && now.edited->id == id);
}
/// Before a saved Look changes under the screens, they keep a copy of how it was.
void LookController::keepLive(const QUuid &id)
{
    if (!needsKeeping(id)) return;
    const auto l = current();
    put({l.id, l}, QStringLiteral("Change Look"));
}

} // namespace amvon
