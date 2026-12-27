#pragma once
#include <QObject>
#include <memory>

namespace amvon {

/// What the system does to time: timers of a program stand still while the computer sleeps, and its clock may be set by hand.
class SystemEvents : public QObject {
    Q_OBJECT
public:
    static SystemEvents *shared();
signals:
    void willSleep();
    void woke();
    void clockChanged();
    /// The computer is in another time zone now. `QTimeZone::systemTimeZone()` knows it already.
    void zoneChanged();
private:
    SystemEvents();
    ~SystemEvents() override;
    struct Private;
    std::unique_ptr<Private> d;
};

/// As long as one of these is kept, the system does not slow down this program's timers while its windows are covered. The computer may still go to sleep.
std::shared_ptr<void> keepTimersExact(const char *reason);

} // namespace amvon
