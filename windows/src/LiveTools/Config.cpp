#include "Config.h"

namespace amvon {

bool TimerLook::fromJson(const QJsonValue &j)
{
    if (!j.isObject()) return false;
    *this = {};
    QByteArray d;
    if (json::read(j["slide"], d)) slide = d;
    if (Transition t; j["transition"].isObject() && json::read(j["transition"], t)) transition = t;
    return true;
}
LiveToolsSettings::LiveToolsSettings(Workspace &ws, QObject *parent) : QObject(parent), store(ws, QStringLiteral("live-tools"), {LiveToolsConfig()}) 
{
    current = store.items().value(0);
    connect(&store, &StoreBase::replaced, this, [this] { current = store.items().value(0); emit changed(); });
}
void LiveToolsSettings::set(const LiveToolsConfig &c)
{
    if (c == current) return;
    current = c;
    store.set({c});
    emit changed();
}
void LiveToolsSettings::setStyle(const std::optional<TimerStyle> &s, const QUuid &timer) { edit([&](auto &c) { if (s) c.timerStyles[text(timer)] = *s; else c.timerStyles.remove(text(timer)); }); }
void LiveToolsSettings::setStyle(const QString &name, UndoHub &undo, const std::optional<TimerStyle> &s, const QUuid &timer, const QString &key)
{
    using V = std::optional<TimerStyle>;
    const V now = hasStyle(timer) ? V(style(timer)) : V();
    undo.change<V>(name, key.isEmpty() ? key : place(text(timer) + key), now, s, [self = QPointer<LiveToolsSettings>(this), timer](const V &v) { if (self) self->setStyle(v, timer); });
}
std::optional<KeyShortcut> LiveToolsSettings::shortcut(const QString &macro) const
{
    const auto i = current.macroShortcuts.constFind(macro);
    if (i == current.macroShortcuts.constEnd()) return std::nullopt;
    return *i;
}
void LiveToolsSettings::setShortcut(const QString &name, UndoHub &undo, const std::optional<KeyShortcut> &s, const QString &macro)
{
    using V = std::optional<KeyShortcut>;
    undo.change<V>(name, {}, shortcut(macro), s, [self = QPointer<LiveToolsSettings>(this), macro](const V &v) {
        if (self) self->edit([&](LiveToolsConfig &c) { if (v) c.macroShortcuts[macro] = *v; else c.macroShortcuts.remove(macro); });
    });
}

} // namespace amvon
