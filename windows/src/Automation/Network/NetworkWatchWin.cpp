#include "Interfaces.h"
#include <QTimer>
#include <winsock2.h>
#include <ws2ipdef.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <netioapi.h>

namespace amvon {

struct NetworkWatch::Private {
    QTimer later; ///< several addresses change at once when a network comes up
    HANDLE handle = nullptr;
    static VOID NETIOAPI_API_ told(PVOID context, PMIB_UNICASTIPADDRESS_ROW, MIB_NOTIFICATION_TYPE)
    {
        auto *t = static_cast<QTimer *>(context);
        QMetaObject::invokeMethod(t, [t] { t->start(); }, Qt::QueuedConnection);
    }
};
NetworkWatch::NetworkWatch(std::function<void()> changed) : d(std::make_unique<Private>())
{
    d->later.setSingleShot(true);
    d->later.setInterval(500);
    QObject::connect(&d->later, &QTimer::timeout, [changed = std::move(changed)] { changed(); });
    if (NotifyUnicastIpAddressChange(AF_INET, &Private::told, &d->later, FALSE, &d->handle) != NO_ERROR) d->handle = nullptr;
}
NetworkWatch::~NetworkWatch() { if (d->handle) CancelMibChangeNotify2(d->handle); }

} // namespace amvon
