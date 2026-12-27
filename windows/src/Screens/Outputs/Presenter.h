#pragma once
#include "OutputPlan.h"
#include "TestPattern.h"
#include <functional>
#include <memory>

class QKeyEvent;

namespace amvon {

/// Whether others in the network can see a signal, and how many do.
struct SignalState {
    enum class State { Starting, Failed, Sending };
    State state = State::Starting;
    QString name;
    int receivers = 0;
    /// A mixer that receives it says it is on its program, or prepared to go there.
    bool isOnProgram = false, isOnPreview = false;
    bool operator==(const SignalState &) const = default;
};
/// One output that is on. It goes off when this is deleted. The controller only knows this much, so tests can stand in for real windows.
class ShownOutput {
public:
    virtual ~ShownOutput() = default;
    virtual void update(const OutputPlan::Item &item) = 0;
    virtual void show(std::optional<TestPattern> pattern) = 0;
};
struct OutputEvents {
    /// The user closed a plain window.
    std::function<void()> closed;
    /// Keys typed while the output is in front. True: they were used.
    std::function<bool(const QKeyEvent &)> key;
    std::function<void(const SignalState &)> state;
};
class OutputPresenter {
public:
    virtual ~OutputPresenter() = default;
    /// `takesKeys`: the output covers the display the operator works on, so Escape has to work without a click.
    virtual std::unique_ptr<ShownOutput> present(const OutputPlan::Item &item, bool takesKeys, const OutputEvents &events) = 0;
    /// A number and its name on every display; none takes them away.
    virtual void label(const QList<DisplayInfo> &) {}
};

} // namespace amvon
