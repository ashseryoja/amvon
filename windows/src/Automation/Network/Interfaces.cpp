#include "Interfaces.h"
#include <QHostAddress>
#include <QHostInfo>
#include <QNetworkInterface>
#include <algorithm>

namespace amvon {

QList<NetworkPlace> NetworkPlace::all()
{
    QList<NetworkPlace> list;
    for (const auto &i : QNetworkInterface::allInterfaces()) {
        if (!(i.flags() & QNetworkInterface::IsUp)) continue;
        const bool local = i.flags() & QNetworkInterface::IsLoopBack;
        for (const auto &a : i.addressEntries()) {
            if (a.ip().protocol() != QHostAddress::IPv4Protocol) continue;
            list.append({local ? QStringLiteral("lo0") : i.name(), local ? QStringLiteral("This computer only") : i.humanReadableName(), a.ip().toString()});
            break;
        }
    }
    std::sort(list.begin(), list.end(), [](const auto &a, const auto &b) { return a.isLocal() != b.isLocal() ? b.isLocal() : a.name < b.name; });
    return list;
}
QString NetworkPlace::localName()
{
    const QString name = QHostInfo::localHostName().section(u'.', 0, 0).toLower();
    return name.isEmpty() ? QString() : name + QStringLiteral(".local");
}
bool isAddress(const QString &s)
{
    // Only the plain forms: QHostAddress would also take "1" or "0x7f.1" for an address.
    QHostAddress a;
    if (!a.setAddress(s)) return false;
    return a.protocol() == QHostAddress::IPv6Protocol || s.count(u'.') == 3;
}

} // namespace amvon
