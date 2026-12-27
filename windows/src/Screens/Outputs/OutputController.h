#pragma once
#include "Core/Feature.h"
#include "OutputPlan.h"
#include "Preferences.h"
#include "TestPattern.h"

namespace amvon {

/// Whether others in the network can see a signal, and how many do.
struct SignalState {
    enum class State { Starting, Failed, Sending };
    State state = State::Starting;
    QString name;
    int receivers = 0;
    bool operator==(const SignalState &) const = default;
};

/// Keeps the real output windows in step with the screens, the displays and the Audience and Stage switches.
// First version, without windows: session win-outputs completes it. The setup pages use the names below.
class OutputController : public QObject {
    Q_OBJECT
public:
    OutputController(AppContext *context, Displays *source, QObject *parent = nullptr);
    ~OutputController() override;
    static OutputController *instance();
    static Store<ScreensPreferences> *preferences();

    const QList<DisplayInfo> &displays() const { return found; }
    /// What is on air.
    const OutputPlan &plan() const { return now; }
    /// What would happen with everything on: tells the setup window about missing displays before the show does.
    const OutputPlan &check() const { return all; }
    QHash<OutputPlan::Key, SignalState> signalStates() const { return states; }
    /// Opens, moves and closes windows until they match the plan. Doing it again changes nothing.
    void apply();
    /// Lets the operator change their mind from the setup window.
    void askAgain(quint32 display);
    void turnEverythingOff();
    /// Called when outputs were turned on but no screen has anywhere to go.
    std::function<void()> needsSetup;

    std::optional<TestPattern> pattern(const QUuid &screen) const { const auto i = patterns.constFind(screen); return i == patterns.constEnd() ? std::nullopt : std::optional(*i); }
    void setPattern(std::optional<TestPattern> p, const QUuid &screen);
    bool isIdentifying() const { return identifying; }
    void keepIdentifying(bool on);
    /// Shows a number on every display for a moment.
    void identify();
signals:
    void displaysChanged();
    void planChanged();
    void checkChanged();
    void patternsChanged();
    void identifyingChanged();
    void signalStatesChanged();
private:
    AppContext *context;
    Displays *source;
    QList<DisplayInfo> found;
    OutputPlan now, all;
    QHash<QUuid, TestPattern> patterns;
    QHash<OutputPlan::Key, SignalState> states;
    bool identifying = false;
};

} // namespace amvon
