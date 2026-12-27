#include "Pace.h"
#include <QtGlobal>
#ifndef Q_OS_WIN
#include "Core/DayTime.h"
#include <chrono>
#include <thread>
#ifdef Q_OS_MACOS
#include <mach/mach_time.h>
#include <pthread.h>
#endif

namespace amvon {

struct Pace::Private {};
Pace::Pace()
{
#ifdef Q_OS_MACOS
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
}
Pace::~Pace() = default;
void Pace::until(double time)
{
    const double left = time - steadySeconds();
    if (left <= 0) return;
#ifdef Q_OS_MACOS
    mach_timebase_info_data_t i;
    mach_timebase_info(&i);
    mach_wait_until(mach_absolute_time() + uint64_t(left * 1e9 * i.denom / i.numer));
#else
    std::this_thread::sleep_for(std::chrono::duration<double>(left));
#endif
}

} // namespace amvon
#endif
