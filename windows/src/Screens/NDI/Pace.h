#pragma once
#include <memory>

namespace amvon {

/// Lets a thread wake up at exact moments. To be made and used on that thread; as long as it is there, the system prefers this thread to others.
class Pace {
public:
    Pace();
    ~Pace();
    /// On the clock of `steadySeconds`.
    void until(double time);
private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace amvon
