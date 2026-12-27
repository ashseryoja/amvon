#pragma once
#include "Core/Feature.h"

namespace amvon {

/// Finds what the user did among everything that ran. One click on a slide also starts its media and macros; only the slide should be recorded.
class ActionRecorder : public QObject {
    Q_OBJECT
public:
    struct Event {
        std::optional<Command> ran; ///< nothing: a slide was shown
        QString document;
        std::optional<ProCue> cue;
        std::optional<int> position;
    };
    struct Action { Command command; std::optional<int> position; bool operator==(const Action &) const = default; };
    explicit ActionRecorder(AppContext *c, QObject *parent = nullptr);
    /// While true, events are not the user's: a timeline or a schedule is running its own commands.
    bool isMuted = false;
    std::function<void(const Action &)> recorded;
    void flush();
    /// `macro` gives the commands of a macro, `own` those a slide runs by itself.
    static QList<Action> actions(const QList<Event> &e, const std::function<QList<Command>(const QString &, const QString &)> &macro, const std::function<QList<Command>(const ProCue &)> &own);
private:
    void add(const Event &e);
    AppContext *context;
    QList<Event> events;
};

} // namespace amvon
