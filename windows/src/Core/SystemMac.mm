#include "System.h"
#include <QCoreApplication>
#import <AppKit/AppKit.h>

namespace amvon {

struct SystemEvents::Private { NSMutableArray *kept = [NSMutableArray new]; };
SystemEvents::SystemEvents() : d(std::make_unique<Private>())
{
    // `d` keeps its observers as long as the program runs.
    auto watch = [this](NSNotificationCenter *c, NSNotificationName name, void (SystemEvents::*signal)()) {
        id o = [c addObserverForName:name object:nil queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *) { [NSTimeZone resetSystemTimeZone]; emit (this->*signal)(); }];
        [d->kept addObject:o];
    };
    watch(NSWorkspace.sharedWorkspace.notificationCenter, NSWorkspaceWillSleepNotification, &SystemEvents::willSleep);
    watch(NSWorkspace.sharedWorkspace.notificationCenter, NSWorkspaceDidWakeNotification, &SystemEvents::woke);
    watch(NSNotificationCenter.defaultCenter, NSSystemClockDidChangeNotification, &SystemEvents::clockChanged);
    watch(NSNotificationCenter.defaultCenter, NSSystemTimeZoneDidChangeNotification, &SystemEvents::zoneChanged);
}
SystemEvents::~SystemEvents() = default;
SystemEvents *SystemEvents::shared() { static auto *s = new SystemEvents; return s; }

std::shared_ptr<void> keepTimersExact(const char *reason)
{
    id<NSObject> a = [NSProcessInfo.processInfo beginActivityWithOptions:NSActivityUserInitiatedAllowingIdleSystemSleep reason:[NSString stringWithUTF8String:reason]];
    void *kept = (__bridge_retained void *)a;
    return std::shared_ptr<void>(kept, [](void *p) { [NSProcessInfo.processInfo endActivity:(__bridge_transfer id<NSObject>)p]; });
}

} // namespace amvon
