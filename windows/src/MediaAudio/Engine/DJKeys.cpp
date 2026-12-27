#include "DJKeys.h"
#include <QCoreApplication>
#include <QKeyEvent>
#include <QQuickItem>
#include <QQuickWindow>

namespace amvon {

namespace {
bool isTyping(QObject *window)
{
    const auto *w = qobject_cast<QQuickWindow *>(window);
    const auto *i = w ? w->activeFocusItem() : nullptr;
    return i && i->property("cursorPosition").isValid() && !i->property("readOnly").toBool();
}
}

DJKeys::DJKeys(MediaEngine *e) : engine(e)
{
    connect(&e->context->workspace()->media, &StoreBase::changed, this, &DJKeys::buildMenu);
    connect(&e->settings, &SettingsBox::changed, this, &DJKeys::buildMenu);
    buildMenu();
    // The filter that was added last is asked first, so this one waits until the program is complete.
    QTimer::singleShot(0, this, [this] { if (qApp) qApp->installEventFilter(this); });
}
/// The Mac's own choice, Control with N and with 0, makes a new presentation on Windows and sets the size there. Whoever never chose anything else gets keys that are free.
std::optional<KeyShortcut> DJKeys::shortcut(Action a) const
{
    const auto &keys = engine->settings.value().djKeys;
    const auto k = keys.constFind(key(a));
    if (k == keys.constEnd()) return std::nullopt;
#ifndef Q_OS_MACOS
    if (a == Action::Next && *k == KeyShortcut(45, KeyShortcut::Control)) return KeyShortcut("F9");
    if (a == Action::Stop && *k == KeyShortcut(29, KeyShortcut::Control)) return KeyShortcut("F8");
#endif
    return *k;
}
void DJKeys::setShortcut(Action a, const std::optional<KeyShortcut> &s) { engine->settings.edit([&](auto &v) { if (s) v.djKeys[key(a)] = *s; else v.djKeys.remove(key(a)); }); }
QList<DJKeys::Entry> DJKeys::entries() const
{
    QList<Entry> r;
    for (const auto &p : engine->library.djPlaylists()) r.append({text(p.id), p.name, p.dj->shortcut, [e = engine, id = p.id] { e->context->commands()->run(Command::playlist(id, Command::PlaylistCommand::Press)); }});
    for (const auto a : actions()) r.append({key(a), title(a), shortcut(a), [self = const_cast<DJKeys *>(this), a] { self->perform(a); }});
    return r;
}
void DJKeys::perform(Action a)
{
    if (a == Action::Next) engine->step(1, OutputLayer::Audio);
    else if (engine->dj.current().isNull()) engine->context->commands()->run(Command::clear(OutputLayer::Audio));
    else engine->dj.stop();
}
bool DJKeys::trigger(const KeyShortcut &s, bool isRepeat)
{
    for (const auto &e : entries()) if (e.shortcut && e.shortcut->matches(s)) { if (!isRepeat) e.run(); return true; }
    return false;
}
bool DJKeys::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() != QEvent::KeyPress || KeyShortcut::isRecording || !qobject_cast<QQuickWindow *>(o)) return false;
    const auto *k = static_cast<QKeyEvent *>(e);
    const KeyShortcut s(*k);
    if (!s.isValid() || (!s.worksWhileTyping() && isTyping(o))) return false;
    return trigger(s, k->isAutoRepeat());
}
QString DJKeys::user(const KeyShortcut &s, const QString &except) const
{
    for (const auto &e : entries()) if (e.id != except && e.shortcut && e.shortcut->matches(s)) return e.title;
    return engine->context->ui()->use(s, owner);
}
std::optional<KeyShortcut> DJKeys::free() const
{
    for (const int k : {18, 19, 20, 21, 23, 22, 26, 28, 25}) if (const KeyShortcut s(k, KeyShortcut::Control); user(s).isEmpty()) return s;
    for (int n = 1; n <= 12; ++n) if (const auto s = KeyShortcut::parse(QStringLiteral("F%1").arg(n)); user(s).isEmpty()) return s;
    return std::nullopt;
}
void DJKeys::buildMenu()
{
    QStringList state;
    QList<UIRegistry::Item> items;
    for (const auto &e : entries()) { state.append(e.id + u'|' + e.title + u'|' + (e.shortcut ? e.shortcut->title() : QString())); items.append({e.title, e.shortcut.value_or(KeyShortcut()), e.run}); }
    if (state == menuState) return;
    menuState = state;
    engine->context->ui()->setMenu(QStringLiteral("DJ"), owner, items);
}

} // namespace amvon
