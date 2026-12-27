#include "System.h"
#include <QCoreApplication>
#include <ctime>
#include <qt_windows.h>

namespace amvon {

// Such messages go to windows, and to all of them only when they stand by themselves: a “message-only” window hears nothing. This one is never shown.
struct SystemEvents::Private {
    HWND window = nullptr;
    static LRESULT CALLBACK receive(HWND w, UINT m, WPARAM a, LPARAM b)
    {
        auto *s = reinterpret_cast<SystemEvents *>(GetWindowLongPtrW(w, GWLP_USERDATA));
        if (s && m == WM_POWERBROADCAST) {
            if (a == PBT_APMSUSPEND) emit s->willSleep();
            else if (a == PBT_APMRESUMEAUTOMATIC) { _tzset(); emit s->woke(); }
            return TRUE;
        }
        // Windows says the same when the clock is set and when the time zone changes.
        if (s && m == WM_TIMECHANGE) { _tzset(); emit s->zoneChanged(); emit s->clockChanged(); return 0; }
        return DefWindowProcW(w, m, a, b);
    }
};
SystemEvents::SystemEvents() : d(std::make_unique<Private>())
{
    const HINSTANCE here = GetModuleHandleW(nullptr);
    WNDCLASSW c{};
    c.lpfnWndProc = Private::receive;
    c.hInstance = here;
    c.lpszClassName = L"AmvonSystemEvents";
    RegisterClassW(&c);
    d->window = CreateWindowExW(0, c.lpszClassName, L"Amvon", WS_OVERLAPPED, 0, 0, 0, 0, nullptr, nullptr, here, nullptr);
    if (d->window) SetWindowLongPtrW(d->window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
}
SystemEvents::~SystemEvents() { if (d->window) DestroyWindow(d->window); }
SystemEvents *SystemEvents::shared() { static auto *s = new SystemEvents; return s; }

// Windows 11 gives programs whose windows are covered coarse timers and slow cores unless they ask for the opposite. Older systems do not know the request and refuse it, which does no harm.
static void setExact(bool on)
{
    PROCESS_POWER_THROTTLING_STATE s{};
    s.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    constexpr ULONG speed = 0x1, timers = 0x4; // PROCESS_POWER_THROTTLING_EXECUTION_SPEED, …_IGNORE_TIMER_RESOLUTION
    s.ControlMask = on ? speed | timers : 0;
    s.StateMask = 0;
    if (!SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &s, sizeof s) && on) {
        s.ControlMask = speed;
        SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &s, sizeof s);
    }
}
std::shared_ptr<void> keepTimersExact(const char *)
{
    static std::weak_ptr<void> shared;
    if (auto s = shared.lock()) return s;
    setExact(true);
    std::shared_ptr<void> s(reinterpret_cast<void *>(quintptr(1)), [](void *) { setExact(false); });
    shared = s;
    return s;
}

} // namespace amvon
