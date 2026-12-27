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
LiveToolsSettings::LiveToolsSettings(const Workspace &ws, QObject *parent) : QObject(parent), store(ws.settingsPath(QStringLiteral("live-tools")), {LiveToolsConfig()}) { if (!store.items().isEmpty()) current = store.items().first(); }
void LiveToolsSettings::set(const LiveToolsConfig &c)
{
    if (c == current) return;
    current = c;
    store.set({c});
    emit changed();
}
void LiveToolsSettings::setStyle(const std::optional<TimerStyle> &s, const QUuid &timer) { edit([&](auto &c) { if (s) c.timerStyles[text(timer)] = *s; else c.timerStyles.remove(text(timer)); }); }

} // namespace amvon
