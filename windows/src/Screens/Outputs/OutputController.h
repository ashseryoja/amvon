#pragma once
#include "Core/Feature.h"
#include "OutputPlan.h"
#include "Preferences.h"
#include "Presenter.h"
#include <QSet>
#include <unordered_map>
#include <utility>

namespace amvon {

/// Hears the answer to a question asked in QML.
class CoverAnswerEar : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    std::function<void(const QString &)> done;
public slots:
    void hear(const QString &answer) { if (const auto f = std::exchange(done, nullptr)) f(answer); }
};
struct KeyHash { size_t operator()(const OutputPlan::Key &k) const noexcept { return qHash(k); } };
/// Keeps the real output windows in step with the screens, the displays and the Audience and Stage switches.
class OutputController : public QObject {
    Q_OBJECT
public:
    /// Without a presenter nothing ever appears: for pictures of the program and tests.
    OutputController(AppContext *context, Displays *source, QObject *parent = nullptr, std::unique_ptr<OutputPresenter> presenter = {});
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
    /// Takes everything away before the program ends, so that receivers hear at once that a signal is gone.
    void finish();
    enum class CoverAnswer { Cover, Window, KeepFree };
    /// Displays showing one of the operator's windows.
    std::function<QSet<quint32>()> occupied;
    /// Asks before covering such a display. The answer may come later; until then the output stays off.
    std::function<void(const DisplayInfo &, std::function<void(CoverAnswer)>)> ask;
    bool isKeepingAwake() const { return awake != nullptr; }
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
    void schedule();
    void switched(bool on);
    void confirmCovering(const DisplayInfo &d);
    void userClosed(const OutputPlan::Key &k);
    bool handle(const QKeyEvent &e);
    QSet<quint32> operatorDisplays() const;
    void askInFront(const DisplayInfo &d, std::function<void(CoverAnswer)> done);
    AppContext *context;
    Displays *source;
    std::unique_ptr<OutputPresenter> presenter;
    struct Open { std::unique_ptr<ShownOutput> output; OutputPlan::Place::Kind kind; };
    std::unordered_map<OutputPlan::Key, Open, KeyHash> windows;
    QSet<quint32> allowed, asking, declined;
    QSet<OutputPlan::Key> dismissed;
    std::shared_ptr<void> awake;
    bool isScheduled = false, isApplying = false;
    int labelled = 0;
    QList<DisplayInfo> found;
    OutputPlan now, all;
    QHash<QUuid, TestPattern> patterns;
    QHash<OutputPlan::Key, SignalState> states;
    bool identifying = false;
};

} // namespace amvon
