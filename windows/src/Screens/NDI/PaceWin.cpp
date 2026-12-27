#include "Core/DayTime.h"
#include "Pace.h"
#include <qt_windows.h>

namespace amvon {

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

struct Pace::Private {
    HANDLE timer = nullptr;
    /// How late the timer may be; the rest is waited out.
    double rest = 0.0005;
};
Pace::Pace() : d(std::make_unique<Private>())
{
    // The usual timer of Windows is right to a sixtieth of a second, which is a whole frame.
    d->timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!d->timer) { d->timer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS); d->rest = 0.002; }
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
}
Pace::~Pace()
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL);
    if (d->timer) CloseHandle(d->timer);
}
void Pace::until(double time)
{
    const double left = time - steadySeconds();
    if (left <= 0) return;
    if (d->timer && left > d->rest) {
        LARGE_INTEGER due;
        due.QuadPart = -static_cast<LONGLONG>((left - d->rest) * 1e7); // negative: from now
        if (SetWaitableTimer(d->timer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(d->timer, INFINITE);
    }
    while (steadySeconds() < time) YieldProcessor();
}

} // namespace amvon
