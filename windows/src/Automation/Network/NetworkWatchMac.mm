#include "Interfaces.h"
#include <QTimer>

namespace amvon {

// Only for development: the program for Windows is told by the system, see NetworkWatchWin.cpp.
struct NetworkWatch::Private { QTimer timer; };
NetworkWatch::NetworkWatch(std::function<void()> changed) : d(std::make_unique<Private>())
{
    d->timer.setInterval(10000);
    QObject::connect(&d->timer, &QTimer::timeout, [changed = std::move(changed)] { changed(); });
    d->timer.start();
}
NetworkWatch::~NetworkWatch() = default;

} // namespace amvon
