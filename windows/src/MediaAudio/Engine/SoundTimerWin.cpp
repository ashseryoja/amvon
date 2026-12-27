#include "Sound.h"
#include <windows.h>
#include <avrt.h>

namespace amvon {

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

SoundTimer::SoundTimer(bool isSound)
{
    // Windows wakes sleeping threads only every 16 ms unless a timer of this kind asks for more.
    timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
    DWORD index = 0;
    if (isSound) task = AvSetMmThreadCharacteristicsW(L"Pro Audio", &index);
}
SoundTimer::~SoundTimer()
{
    if (task) AvRevertMmThreadCharacteristics(HANDLE(task));
    if (timer) CloseHandle(HANDLE(timer));
}
void SoundTimer::waitUntil(std::chrono::steady_clock::time_point t)
{
    using namespace std::chrono;
    const auto left = duration_cast<nanoseconds>(t - steady_clock::now()).count() / 100;
    if (left <= 0) return;
    LARGE_INTEGER due;
    due.QuadPart = -LONGLONG(left);
    if (timer && SetWaitableTimer(HANDLE(timer), &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(HANDLE(timer), 100);
    else Sleep(DWORD(left / 10000 + 1));
}

} // namespace amvon
